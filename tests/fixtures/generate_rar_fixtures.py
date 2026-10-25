#!/usr/bin/env python3
"""Prepare tiny stored RAR3/RAR5 fixtures using only Python's standard library.

This is an offline fixture builder, not part of KetupaView's build or runtime.
It emits the documented stored (uncompressed) form of each archive version.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import random
import struct
import zlib


RAR3_SIGNATURE = b"Rar!\x1a\x07\x00"
RAR5_SIGNATURE = b"Rar!\x1a\x07\x01\x00"
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def vint(value: int) -> bytes:
    if value < 0:
        raise ValueError("RAR variable integers cannot be negative")
    encoded = bytearray()
    while value >= 0x80:
        encoded.append((value & 0x7F) | 0x80)
        value >>= 7
    encoded.append(value)
    return bytes(encoded)


def png_chunk(kind: bytes, payload: bytes) -> bytes:
    body = kind + payload
    return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body))


def png_image(width: int, height: int, color: tuple[int, int, int] | None,
              seed: int = 0) -> bytes:
    if color is None:
        generator = random.Random(seed)
        rows = (b"\x00" + generator.randbytes(width * 3) for _ in range(height))
    else:
        row = bytes(color) * width
        rows = (b"\x00" + row for _ in range(height))
    pixels = b"".join(rows)
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (PNG_SIGNATURE + png_chunk(b"IHDR", header) +
            png_chunk(b"IDAT", zlib.compress(pixels, level=1)) +
            png_chunk(b"IEND", b""))


def rar5_block(block_type: int, flags: int, fields: bytes,
               extra: bytes = b"", data: bytes = b"") -> bytes:
    if extra:
        flags |= 0x01
    if data:
        flags |= 0x02
    body = bytearray(vint(block_type) + vint(flags))
    if extra:
        body.extend(vint(len(extra)))
    if data:
        body.extend(vint(len(data)))
    body.extend(fields)
    body.extend(extra)
    size = vint(len(body))
    return struct.pack("<I", zlib.crc32(size + body)) + size + body + data


def rar5_file(name: str, data: bytes, encrypted: bool = False) -> bytes:
    name_bytes = name.encode("utf-8")
    file_flags = 0x04  # CRC32 is present.
    fields = bytearray(vint(file_flags) + vint(len(data)) + vint(0o100644) +
                       struct.pack("<I", zlib.crc32(data)) +
                       vint(0) + vint(1) + vint(len(name_bytes)) +
                       name_bytes)
    extra = b""
    if encrypted:
        # A valid RAR5 encryption record marker is enough to exercise the
        # reader's encrypted-entry rejection path; ciphertext/password support
        # is intentionally not implemented by KetupaView.
        record = (vint(1) + vint(0) + vint(0) + b"\x00" +
                  bytes(range(16)) + bytes(range(16, 32)))
        extra = vint(len(record)) + record
    return rar5_block(2, 0x02, bytes(fields), extra, data)


def rar5_archive(files: list[tuple[str, bytes]]) -> bytes:
    result = bytearray(RAR5_SIGNATURE)
    result.extend(rar5_block(1, 0, vint(0)))
    for name, data in files:
        result.extend(rar5_file(name, data))
    result.extend(rar5_block(5, 0, vint(0)))
    return bytes(result)


def rar5_solid_archive(base_archive: bytes) -> bytes:
    # Preserve the upstream RAR5 solid-compressed text stream, then append
    # original stored image members so the production reader can exercise page
    # listing, extraction and solid-stream skipping without an authoring tool.
    end_block = rar5_block(5, 0x04, vint(0))
    if not base_archive.startswith(RAR5_SIGNATURE) or not base_archive.endswith(end_block):
        raise ValueError("solid base must be the documented RAR5 fixture with a valid end block")
    pages = [
        ("nested/page2.png", png_image(9, 6, (20, 60, 220))),
        ("nested/page10.png", png_image(9, 6, (220, 30, 40))),
        ("日本語/雪.png", png_image(9, 6, (170, 50, 190))),
    ]
    appended = b"".join(rar5_file(name, data) for name, data in pages)
    return base_archive[:-len(end_block)] + appended + end_block


def rar5_encrypted_archive() -> bytes:
    data = b"ciphertext-not-decrypted"
    result = bytearray(RAR5_SIGNATURE)
    result.extend(rar5_block(1, 0, vint(0)))
    result.extend(rar5_file("nested/encrypted.png", data, encrypted=True))
    result.extend(rar5_block(5, 0, vint(0)))
    return bytes(result)


def rar5_many_entry_archive(entry_count: int) -> bytes:
    result = bytearray(RAR5_SIGNATURE)
    result.extend(rar5_block(1, 0, vint(0)))
    for index in range(entry_count):
        result.extend(rar5_file(f"entry{index:06d}.txt", b"x"))
    result.extend(rar5_block(5, 0, vint(0)))
    return bytes(result)


def rar3_header(block_type: int, flags: int, body: bytes,
                additional_size: int | None = None) -> bytes:
    size = 7 + len(body) + (4 if additional_size is not None else 0)
    content = (bytes((block_type,)) + struct.pack("<HH", flags, size) +
               (struct.pack("<I", additional_size) if additional_size is not None else b"") +
               body)
    return struct.pack("<H", zlib.crc32(content) & 0xFFFF) + content


def rar3_file(name: str, data: bytes) -> bytes:
    encoded_name = name.encode("ascii")
    body = (struct.pack("<I", len(data)) + b"\x00" +
            struct.pack("<I", zlib.crc32(data)) + struct.pack("<I", 0) +
            bytes((29, 0x30)) + struct.pack("<H", len(encoded_name)) +
            struct.pack("<I", 0x20) + encoded_name)
    return rar3_header(0x74, 0x8000, body, len(data)) + data


def rar3_archive(files: list[tuple[str, bytes]]) -> bytes:
    result = bytearray(RAR3_SIGNATURE)
    result.extend(rar3_header(0x73, 0, bytes(6)))
    for name, data in files:
        result.extend(rar3_file(name, data))
    result.extend(rar3_header(0x7B, 0, b""))
    return bytes(result)


def write_fixture(directory: Path, name: str, data: bytes) -> None:
    target = directory / name
    if target.exists():
        raise FileExistsError(f"refusing to overwrite fixture: {target}")
    target.write_bytes(data)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path, help="new, non-existing output directory")
    parser.add_argument(
        "--solid-base", type=Path,
        default=Path(__file__).with_name("rar5_solid_base.rar"),
        help="upstream libarchive RAR5 solid test fixture used for the solid navigation sample",
    )
    parser.add_argument("--gif", type=Path, default=Path(__file__).with_name("animated.gif"))
    parser.add_argument("--still-webp", type=Path,
                        default=Path(__file__).with_name("still.webp"))
    parser.add_argument("--animated-webp", type=Path,
                        default=Path(__file__).with_name("animated.webp"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)

    blue = png_image(9, 6, (20, 60, 220))
    red = png_image(9, 6, (220, 30, 40))
    green = png_image(9, 6, (30, 190, 70))
    violet = png_image(9, 6, (170, 50, 190))
    oversized = png_image(1024, 1024, None, seed=20261024)
    corrupt = b"this is deliberately not a PNG image"

    write_fixture(args.output, "rar3_images.rar", rar3_archive([
        ("nested/page10.png", red), ("nested/page2.png", blue),
    ]))
    write_fixture(args.output, "rar5_images.rar", rar5_archive([
        ("nested/page10.png", red), ("nested/page2.png", blue),
        ("日本語/雪.png", violet),
        # The first normalized member identity remains the selected one.
        ("nested/page2.png", red),
    ]))
    write_fixture(args.output, "rar5_solid_images.rar",
                  rar5_solid_archive(args.solid_base.read_bytes()))
    cbr = rar5_archive([
        ("nested/page1.png", blue), ("nested/page2.png", oversized),
        ("nested/page3.png", green), ("nested/page10.png", red),
        ("nested/page11.png", corrupt), ("日本語/雪.png", violet),
        ("../unsafe.png", green),
    ])
    write_fixture(args.output, "cbr_navigation.cbr", cbr)
    write_fixture(args.output, "rar5_encrypted.rar", rar5_encrypted_archive())
    write_fixture(args.output, "rar5_many_headers.rar",
                  rar5_many_entry_archive(100_001))
    media_files = [
        ("comic/animated.gif", args.gif.read_bytes()),
        ("comic/animated.webp", args.animated_webp.read_bytes()),
        ("comic/still.webp", args.still_webp.read_bytes()),
    ]
    write_fixture(args.output, "rar5_media.cbr", rar5_archive(media_files))
    print(f"Generated RAR3/RAR5 stored fixtures in {args.output}")
    print(f"Oversized PNG payload: {len(oversized)} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
