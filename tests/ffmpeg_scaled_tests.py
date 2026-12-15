# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise private tracks using a synthetic clip and the standalone replay probe."""
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from prepare_movie_cache import prepare, probe


def test(app, root):
    frames = 64
    raw = root / "source.h264"
    movie = root / "movie.usm"
    sample = root / "probe.stream"
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                    "testsrc2=size=1920x1088:rate=30", "-frames:v", str(frames),
                    "-c:v", "libx264", "-preset", "ultrafast", "-threads", "2",
                    "-x264-params", "keyint=30:scenecut=0:repeat-headers=1:aud=1:bframes=0",
                    "-f", "h264", raw], check=True)
    with raw.open("rb") as src, movie.open("wb") as usm, sample.open("wb") as stream:
        for p in probe(raw, 1920, 1088, frames):
            src.seek(int(p["pos"]))
            data = src.read(int(p["size"]))
            usm.write(struct.pack(">4sIBB22x", b"@SFV", len(data) + 24, 0, 24) + data)
            stream.write(struct.pack("<I", len(data)) + data)
    original = movie.read_bytes()
    cache = root / "cache"

    def run(kind, reset=True):
        env = dict(os.environ, CFB_VIDEO_DECODER="cpu", CFB_MOVIE_CACHE=str(cache))
        for key in ("CFB_LATENCY_CSV", "CFB_TEST_NO_RESET", "CFB_VIDEO_STATS"):
            env.pop(key, None)
        if reset:
            env["CFB_VIDEO_STATS"] = "1"
        else:
            env["CFB_TEST_NO_RESET"] = "1"
        proc = subprocess.run([app, sample, "avc1080", str(frames), "0"],
                              capture_output=True, env=env, text=True, errors="replace", timeout=90)
        pixels = re.findall(r"pixel (\w+)", proc.stdout)
        stamps = re.findall(r"frames 64/64 hash \w+ pts (\w+)", proc.stdout)
        if (proc.returncode or len(pixels) != 2 * frames or pixels[:frames] != pixels[frames:]
                or len(stamps) != 2 or stamps[0] != stamps[1]
                or proc.stderr.count("verified local 720p") != (0 if kind == "original" else 2)
                or proc.stderr.count("scaled track failed") != (2 if kind == "fallback" else 0)
                or (reset and proc.stderr.count("0 unmatched packets") != 2)):
            raise RuntimeError(f"{kind} probe failed {proc.returncode} {proc.stderr}")
        return pixels[:frames], stamps[0]

    baseline, pts = run("original")
    prepare(movie, cache)
    target, = cache.glob("*.cfbv")
    saved = target.read_bytes()
    try:
        prepare(movie, cache)
    except FileExistsError:
        pass
    else:
        raise AssertionError("duplicate cache was replaced")
    assert saved == target.read_bytes() and original == movie.read_bytes()
    scaled, clock = run("scaled")
    assert scaled != baseline and clock == pts
    assert run("scaled", reset=False) == (scaled, pts)
    offset = 8
    for _ in range(35):
        offset += 68 + struct.unpack_from("<I", saved, offset + 64)[0]
    for corruption in ("short", "source", "content", "size"):
        bad = bytearray(saved)
        if corruption == "short":
            del bad[offset + 71:]
        elif corruption == "size":
            struct.pack_into("<I", bad, offset + 64, 0xffffffff)
        else:
            bad[offset + (0 if corruption == "source" else 70)] ^= 1
        target.write_bytes(bad)
        assert run("fallback") == (scaled[:35] + baseline[35:], pts), corruption
    print("PASS missing, scaled, reset, consecutive streams, timestamps, duplicate, "
          "truncation, wrong source, bit flip, oversized packet and exact original recovery")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(sys.argv[1]).resolve(strict=True), Path(tmp))
