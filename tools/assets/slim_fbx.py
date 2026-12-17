"""Slim library FBX files before packing. Nothing the engine reads changes.

The exporter deflates every array on its own, which hides the same key times and
the same bone names from the packer's own, better compressor: the arrays are
stored plain again. A creature whose clips come from a bank (--still) also drops
its FBX animation, which nobody has played since the bank was baked.

The untouched file is kept beside it as NAME.full.fbx and is always the source.

Usage: python tools/assets/slim_fbx.py FILE.fbx [...] [--still FILE.fbx ...]
"""
from pathlib import Path
import argparse
import shutil
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
from strip_fbx_animation import parse, serialize, strip_animation  # noqa: E402


def inflate(node):
    for i, prop in enumerate(node.props):
        if prop[:1] in b"fdlibc":
            count, encoding, size = struct.unpack_from("<III", prop, 1)
            if encoding == 1:
                raw = zlib.decompress(prop[13:13+size])
                node.props[i] = prop[:1]+struct.pack("<III", count, 0, len(raw))+raw
    for child in node.children:
        inflate(child)


def slim(path, still):
    full = path.with_name(path.stem+".full.fbx")
    if not full.exists():
        shutil.copyfile(path, full)
    data = full.read_bytes()
    if still:
        data = strip_animation(data)
    header, roots, footer = parse(data)
    for node in roots:
        inflate(node)
    path.write_bytes(serialize(header, roots, footer))
    print(f"{path.name}: {full.stat().st_size:,} -> {path.stat().st_size:,} bytes on disk")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="*", type=Path)
    parser.add_argument("--still", nargs="*", type=Path, default=[])
    args = parser.parse_args()
    for path in args.files:
        slim(path, False)
    for path in args.still:
        slim(path, True)


if __name__ == "__main__":
    main()
