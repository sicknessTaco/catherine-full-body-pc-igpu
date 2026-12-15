# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate a private optional 720p track. Never modify the source USM."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

# Version 1 is for the game's progressive, low-delay 1920 x 1088 AVC stream.
MAGIC = b"CFB720P1"

def packets(path):
    with path.open("rb") as stream:
        while header := stream.read(32):
            if len(header) != 32:
                raise ValueError("short USM header")
            size = int.from_bytes(header[4:8], "big")
            offset, pad = header[9], int.from_bytes(header[10:12], "big")
            if not 24 <= size <= 64*1024*1024:
                raise ValueError("bad USM chunk")
            if header[:4] != b"@SFV" or header[12] or header[15] & 3:
                stream.seek(size-24, 1)
                continue
            length = size-offset-pad
            if offset < 24 or not 0 < length <= 2*1024*1024:
                raise ValueError("bad USM video payload")
            stream.seek(offset-24, 1)
            packet = stream.read(length)
            if len(packet) != length:
                raise ValueError("short USM video payload")
            yield packet
            stream.seek(pad, 1)

def probe(path, width, height, count):
    cmd = ["ffprobe", "-v", "error", "-f", "h264", "-show_entries",
           "stream=codec_name,width,height,has_b_frames,pix_fmt,field_order:packet=pos,size,flags",
           "-of", "json", str(path)]
    info = json.loads(subprocess.check_output(cmd))
    stream, = info["streams"]
    if (stream["codec_name"],stream["width"],stream["height"],stream["has_b_frames"],
        stream["pix_fmt"],stream.get("field_order")) != ("h264",width,height,0,"yuv420p","progressive"):
        raise ValueError("unsupported AVC format or frame reordering")
    frames = info["packets"]
    if len(frames) != count or "K" not in frames[0]["flags"]:
        raise ValueError("missing frames or missing initial key picture")
    return frames

def prepare(movie, directory):
    directory.mkdir(parents=True,exist_ok=True)
    # Avoid re-extracting the entire source on a second pass. Never replace
    # a track even if another clip starts with precisely the same packet.
    with movie.open("rb") as check:
        if check.read(4) not in (b"CRID", b"@SFV"):
            raise ValueError("not a USM")
    first = next(packets(movie), None)
    if not first or b"\x00\x00\x01\x67" not in first:
        raise ValueError("missing initial AVC sequence header")
    target = directory / (hashlib.sha256(first).hexdigest() + ".cfbv")
    if target.exists():
        raise FileExistsError(target)
    with tempfile.TemporaryDirectory(dir=directory) as tmp:
        source = Path(tmp) / "input.h264"
        scaled = Path(tmp) / "scaled.h264"
        index = []
        with source.open("wb") as raw:
            for packet in packets(movie):
                index.append((raw.tell(),len(packet),hashlib.sha256(packet).digest()))
                raw.write(packet)
        if not index:
            raise ValueError("no video access units")
        entries = probe(source,1920,1088,len(index))
        last_key = 0
        for i, (meta,(pos,n,_)) in enumerate(zip(entries,index)):
            if (int(meta["pos"]),int(meta["size"])) != (pos,n):
                raise ValueError("expected exactly one picture per USM packet")
            if "K" in meta["flags"]:
                last_key = i
            if i-last_key >= 200 or pos+n-index[last_key][0] > 12*1024*1024:
                raise ValueError("recovery window too long")
        if target.stem != index[0][2].hex():
            raise ValueError("movie changed during preparation")
        subprocess.run(["ffmpeg","-nostdin","-v","error","-threads","2","-f","h264","-i",str(source),
                        "-vf","scale=1280:720:flags=bicubic,setsar=1","-fps_mode","passthrough",
                        "-pix_fmt","yuv420p","-c:v","libx264","-threads","2","-preset","veryfast",
                        "-crf","18","-tune","fastdecode","-x264-params",
                        "bframes=0:ref=1:keyint=30:scenecut=0:open-gop=0:repeat-headers=1:aud=1",
                        "-f","h264",str(scaled)],check=True)
        output = probe(scaled,1280,720,len(index))
        result = Path(tmp) / "video.tmp"
        with result.open("xb") as writer, scaled.open("rb") as reader:
            writer.write(MAGIC)
            for (pos,n,digest), meta in zip(index,output):
                reader.seek(int(meta["pos"]))
                length = int(meta["size"])
                compressed = reader.read(length)
                if not 0 < length <= 2*1024*1024 or len(compressed)!=length:
                    raise ValueError("bad scaled access unit")
                writer.write(digest + hashlib.sha256(compressed).digest())
                writer.write(struct.pack("<I",length))
                writer.write(compressed)
        # Publish only complete files, without clobbering an existing cache.
        if os.name == "nt":
            result.rename(target)  # Windows refuses an existing destination.
        else:
            target.hardlink_to(result)
        print(movie.name,len(index),"frames",target.name,target.stat().st_size,"bytes")

if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library", action="store_true",
                        help="scan movie directories and skip existing or incompatible entries")
    parser.add_argument("directory",type=Path)
    parser.add_argument("movies",type=Path,nargs="+")
    args = parser.parse_args()
    if not all(shutil.which(name) for name in ("ffmpeg", "ffprobe")):
        parser.error("ffmpeg and ffprobe must be available on PATH")
    paths = args.movies
    if args.library:
        paths = sorted(p for parent in paths for p in parent.glob("*.usm") if p.is_file())
        if not paths:
            parser.error("no USM movies found")
    args.directory.mkdir(parents=True, exist_ok=True)
    failed = existing = skipped = made = 0
    for number, path in enumerate(paths, 1):
        if args.library:
            print(f"[{number}/{len(paths)}] {path.name}", flush=True)
            if shutil.disk_usage(args.directory).free < 3 * path.stat().st_size + 2**31:
                parser.error("low disk space, stopping before the next movie")
        try:
            prepare(path, args.directory)
            made += 1
        except FileExistsError:
            existing += 1
            print("already present, keeping existing track")
        except (ValueError, KeyError) as error:
            if not args.library:
                raise
            skipped += 1
            print("skipped", error)
        except subprocess.CalledProcessError as error:
            if not args.library:
                raise
            failed += 1
            print("failed", error.cmd[0], error.returncode)
    print(f"created {made}, present {existing}, skipped {skipped}, errors {failed}")
    raise SystemExit(int(failed > 0))

