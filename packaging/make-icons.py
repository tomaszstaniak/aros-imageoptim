#!/usr/bin/env python3
"""Make the package's AROS icons from the PNGs in assets/runtime.

    packaging/make-icons.py OUTPUT_DIR

An AROS icon here is the PNG itself with an icOn chunk after IHDR that carries
the DiskObject attributes (type, stack, default tool, drawer window). Writes
ImageOptim.info (the program), drawer.info (the drawer) and ReadMe.info.
"""
import struct
import sys
import zlib
from pathlib import Path

RUNTIME = Path(__file__).resolve().parents[1] / "assets/runtime"
ATTR_DRAWERX, ATTR_DRAWERY = 0x80001003, 0x80001004
ATTR_DRAWERWIDTH, ATTR_DRAWERHEIGHT = 0x80001005, 0x80001006
ATTR_STACKSIZE, ATTR_DEFAULTTOOL = 0x80001009, 0x8000100A
ATTR_TYPE, ATTR_FRAMELESS = 0x8000100F, 0x80001010
WBDRAWER, WBTOOL, WBPROJECT = 2, 3, 4


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def png(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        raise ValueError(f"not a PNG: {path}")
    if struct.unpack(">II", data[16:24]) != (64, 64):
        raise ValueError(f"expected 64x64: {path}")
    return data


def icon(data, attrs):
    body = b""
    for tag, value in attrs:
        body += struct.pack(">I", tag)
        body += value.encode("latin-1") + b"\0" if isinstance(value, str) else struct.pack(">I", value)
    return data[:33] + chunk(b"icOn", body) + data[33:]


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    icons = {
        # The program sets its own minimum stack (__stack); 256 KiB here for
        # systems that would start it with less.
        "ImageOptim.info": (png(RUNTIME / "imageoptim-64.png"),
                            [(ATTR_TYPE, WBTOOL), (ATTR_STACKSIZE, 262144), (ATTR_FRAMELESS, 1)]),
        "drawer.info": (png(RUNTIME / "tabler/folder.png"),
                        [(ATTR_TYPE, WBDRAWER), (ATTR_FRAMELESS, 1), (ATTR_DRAWERX, 80), (ATTR_DRAWERY, 60),
                         (ATTR_DRAWERWIDTH, 420), (ATTR_DRAWERHEIGHT, 200)]),
        "ReadMe.info": (png(RUNTIME / "tabler/file-text.png"),
                        [(ATTR_TYPE, WBPROJECT), (ATTR_FRAMELESS, 1), (ATTR_DEFAULTTOOL, "SYS:Utilities/MultiView")]),
    }
    for name, (data, attrs) in icons.items():
        (out / name).write_bytes(icon(data, attrs))
        print(out / name)


if __name__ == "__main__":
    main()
