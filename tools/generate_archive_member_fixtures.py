#!/usr/bin/env python3
"""Generate isolated, deterministic local ZIP/CBZ member-read fixtures."""

from __future__ import annotations

import argparse
import csv
import hashlib
import random
import struct
import zlib
import zipfile
from pathlib import Path


def png_chunk(kind: bytes, data: bytes) -> bytes:
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def make_exact_png(total_bytes: int = 536_323) -> bytes:
    width, height = 400, 300
    raw = bytearray()
    random_bytes = random.Random(0xD4EA).randbytes(width * 3 * height)
    stride = width * 3
    for row in range(height):
        raw.append(0)  # PNG filter: None
        start = row * stride
        raw.extend(random_bytes[start:start + stride])
    compressed = zlib.compress(bytes(raw), 6)
    chunks = [png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)),
              png_chunk(b"IDAT", compressed)]
    base = 8 + sum(map(len, chunks)) + 12
    text_length = total_bytes - base - 12  # length field + type + CRC
    if text_length < len(b"pad\0"):
        raise ValueError("PNG target size is too small")
    padding = (b"pad\0" + b"x" * (text_length - 4))
    png = b"\x89PNG\r\n\x1a\n" + b"".join(chunks) + png_chunk(b"tEXt", padding) + png_chunk(b"IEND", b"")
    if len(png) != total_bytes:
        raise AssertionError(f"generated PNG size {len(png)} != {total_bytes}")
    return png


def create_fixture(path: Path, entry_count: int, compression: int) -> list[dict[str, object]]:
    target_positions = {"early": 0, "middle": (entry_count - 1) // 2,
                        "trace_315": 315, "late": entry_count - 1}
    if entry_count <= 315:
        raise ValueError("entry count must exceed 315")
    image = make_exact_png()
    targets = {position: label for label, position in target_positions.items()}
    payload_seed = 0xA11CE
    members: list[tuple[str, bytes]] = []
    for index in range(entry_count):
        if index in targets:
            name = f"images/{targets[index]}.png"
            data = image
        else:
            name = f"payload/opaque_{index:05d}.bin"
            data = random.Random(payload_seed + index).randbytes(32 * 1024)
        members.append((name, data))

    zip_compression = zipfile.ZIP_STORED if compression == "stored" else zipfile.ZIP_DEFLATED
    zip_level = None if compression == "stored" else 6
    with zipfile.ZipFile(path, "x", compression=zip_compression,
                         compresslevel=zip_level, allowZip64=True) as archive:
        for name, data in members:
            info = zipfile.ZipInfo(name, (2020, 1, 2, 3, 4, 6))
            info.compress_type = zip_compression
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data, compress_type=zip_compression,
                             compresslevel=zip_level)

    digest = hashlib.sha256(image).hexdigest()
    return [{"archive": path.name, "archive_bytes": path.stat().st_size,
             "entries": entry_count, "compression": compression,
             "position": label, "member_index": index,
             "member": f"images/{label}.png", "member_bytes": len(image),
             "member_sha256": digest}
            for label, index in target_positions.items()]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--entries", type=int, default=500)
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(f"refusing to reuse fixture root: {args.output}")
    # Keep early, middle, trace_315, and late targets at distinct physical indexes.
    if not 317 <= args.entries <= 10_000:
        parser.error("--entries must be between 317 and 10000")
    args.output.mkdir(parents=True, exist_ok=False)
    records: list[dict[str, object]] = []
    for extension in ("zip", "cbz"):
        for compression in ("stored", "deflate"):
            name = f"generated_{args.entries}_{compression}.{extension}"
            records.extend(create_fixture(args.output / name, args.entries, compression))
    manifest = args.output / "fixture_manifest.csv"
    with manifest.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=records[0].keys())
        writer.writeheader()
        writer.writerows(records)
    for record in records:
        print(f"{record['archive']}: {record['entries']} entries, {record['compression']}, "
              f"{record['position']} member index {record['member_index']}, "
              f"{record['member_bytes']} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
