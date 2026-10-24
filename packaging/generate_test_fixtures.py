#!/usr/bin/env python3
"""Create small ZIP/CBZ acceptance fixtures using only the Python stdlib."""

import binascii
import pathlib
import struct
import sys
import zipfile
import zlib


def png(color: tuple[int, int, int]) -> bytes:
    width, height = 16, 12
    raw = b"".join(b"\x00" + bytes(color) * width for _ in range(height))

    def chunk(kind: bytes, data: bytes) -> bytes:
        payload = kind + data
        return struct.pack(">I", len(data)) + payload + struct.pack(">I", binascii.crc32(payload))

    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw))
        + chunk(b"IEND", b"")
    )


def create_set(base: pathlib.Path, archive_name: str) -> None:
    base.mkdir(parents=True, exist_ok=True)
    (base / "z-folder").mkdir(exist_ok=True)
    (base / "z-folder" / "page.png").write_bytes(png((0, 255, 0)))
    with zipfile.ZipFile(base / archive_name, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("nested/page10.png", png((255, 0, 0)))
        archive.writestr("nested/page2.png", png((0, 0, 255)))
    with zipfile.ZipFile(base / "empty.cbz", "w"):
        pass


def create_natural_folder(base: pathlib.Path) -> None:
    base.mkdir(parents=True, exist_ok=True)
    (base / "page10.png").write_bytes(png((255, 0, 0)))
    (base / "page2.png").write_bytes(png((0, 0, 255)))


if __name__ == "__main__":
    root = pathlib.Path(sys.argv[1]).resolve()
    create_set(root / "cbz", "sample.cbz")
    create_set(root / "zip", "sample.zip")
    create_natural_folder(root / "natural")
    print(root)
