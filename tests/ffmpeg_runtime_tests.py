"""Check the packaged Windows DLLs from a fresh Python process.

python tests/ffmpeg_runtime_tests.py <runtime-directory> [--device]
Registration and device creation do not prove that a movie used the hardware.
Use CFB_VIDEO_STATS=1 with a real clip to verify transfers and output timing.
"""
import argparse
import ctypes as c
import os
from pathlib import Path


def function(dll, name, result, *args):
    fn = getattr(dll, name)
    fn.restype, fn.argtypes = result, list(args)
    return fn


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def load(path, library, major):
    dll = c.CDLL(str(path / f"{library}-{major}.dll"))
    version = function(dll, library + "_version", c.c_uint)()
    require(version >> 16 == major, f"{library} ABI mismatch")
    print(library, version >> 16, version >> 8 & 255, version & 255)
    return dll


class Config(c.Structure):
    _fields_ = [("pix_fmt", c.c_int), ("methods", c.c_int), ("device_type", c.c_int)]


def test(path, device):
    with os.add_dll_directory(str(path)):
        util = load(path, "avutil", 60)
        codec = load(path, "avcodec", 62)
        load(path, "swscale", 9)
        release = function(util, "av_version_info", c.c_char_p)()
        pin = (Path(__file__).resolve().parents[1] / "gpu/ffmpeg.txt").read_text(encoding="utf-8")
        expected = next(line.split()[1] for line in pin.splitlines() if line.startswith("version "))
        require(release.decode() == expected, f"FFmpeg pin mismatch {release!r}")
        config = function(codec, "avcodec_configuration", c.c_char_p)().split()
        require(b"--enable-d3d11va" in config and b"--enable-gpl" not in config, "unexpected build")
        lookup = function(codec, "avcodec_find_decoder_by_name", c.c_void_p, c.c_char_p)
        hw = function(codec, "avcodec_get_hw_config", c.POINTER(Config), c.c_void_p, c.c_int)
        backend = function(util, "av_hwdevice_find_type_by_name", c.c_int, c.c_char_p)(b"d3d11va")
        pixel = function(util, "av_get_pix_fmt", c.c_int, c.c_char_p)(b"d3d11")
        require(backend > 0 and pixel >= 0, "D3D11VA missing")
        for name in (b"h264", b"hevc"):
            decoder = lookup(name)
            require(decoder, f"missing {name!r} decoder")
            for index in range(64):
                entry = hw(decoder, index)
                require(entry, f"no D3D11 device context for {name!r}")
                item = entry.contents
                if item.device_type == backend and item.pix_fmt == pixel and item.methods & 1:
                    print(name.decode(), "D3D11VA registered")
                    break
            else:
                raise RuntimeError("invalid FFmpeg hardware configuration list")
        if device:
            create = function(util, "av_hwdevice_ctx_create", c.c_int, c.POINTER(c.c_void_p),
                              c.c_int, c.c_char_p, c.c_void_p, c.c_int)
            release_ref = function(util, "av_buffer_unref", None, c.POINTER(c.c_void_p))
            ref = c.c_void_p()
            try:
                rc = create(c.byref(ref), backend, None, None, 0)
                require(rc == 0 and ref.value, f"D3D11VA device creation failed {rc}")
                print("D3D11VA device created")
            finally:
                release_ref(c.byref(ref))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("--device", action="store_true")
    args = parser.parse_args()
    test(args.path.resolve(strict=True), args.device)
