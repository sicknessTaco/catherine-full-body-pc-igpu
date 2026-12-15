"""Run the standalone probe with the packaged DLLs and external ffmpeg/ffprobe.

The synthetic input has B frames and a closed GOP longer than the packet cap.
Only the probe executable intercepts av_hwframe_transfer_data.
"""
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile


def generate(folder, codec, count):
    lib = "264" if codec == "h264" else "265"
    src = folder / ("test." + codec)
    opts = "keyint=260:scenecut=0:open-gop=0:repeat-headers=1:bframes=3"
    if codec == "hevc":
        opts += ":pools=1:frame-threads=1:log-level=error"
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-f", "lavfi", "-i",
                    "testsrc2=size=320x192:rate=30", "-frames:v", str(count), "-c:v",
                    "libx" + lib, "-preset", "ultrafast", "-threads", "1",
                    "-x" + lib + "-params", opts, "-f", codec, src], check=True)
    data = src.read_bytes()
    info = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-show_entries",
                                               "packet=pos,size", "-of", "json", src]))
    sample = folder / (codec + ".stream")
    with sample.open("wb") as f:
        for packet in info["packets"]:
            start, size = int(packet["pos"]), int(packet["size"])
            f.write(struct.pack("<I", size) + data[start:start + size])
    return sample


def test(app, folder, codec):
    count = 300
    sample = generate(folder, codec, count)
    hashes = []
    for mode, fault in [("cpu", 0), ("auto", 0), ("auto", 261), ("auto", 280), ("auto", 300)]:
        env = dict(os.environ, CFB_VIDEO_STATS="1", CFB_VIDEO_DECODER=mode)
        env.pop("CFB_LATENCY_CSV", None)
        proc = subprocess.run([app, sample, codec, str(count), str(fault)], env=env,
                              capture_output=True, text=True, errors="replace", timeout=90)
        print(codec, mode, fault, proc.stdout.strip(), flush=True)
        if proc.returncode:
            raise RuntimeError(f"probe failed ({proc.returncode}) {proc.stderr}")
        runs = 1 if fault else 2
        result = re.findall(r"frames 300/300 hash (\w+) pts (\w+)", proc.stdout)
        if len(result) != runs:
            raise RuntimeError(proc.stdout)
        hashes.extend(result)
        if mode == "auto":
            expected = ["replay limit reached", "keyframe replay available again",
                        "switching to CPU" if fault else "300 hardware transfers"]
            if any(proc.stderr.count(item) != runs for item in expected):
                raise RuntimeError(proc.stderr)
    if len(set(hashes)) != 1:
        raise RuntimeError(f"mismatched pixels or timestamps {hashes}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as root:
        for name in ("h264", "hevc"):
            test(Path(sys.argv[1]).resolve(strict=True), Path(root), name)

