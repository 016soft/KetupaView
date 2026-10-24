#!/usr/bin/env python3
"""Produce deterministic, synthetic ZIP/CBZ listing fixtures."""

from __future__ import annotations

import argparse
import csv
import random
import zipfile
from pathlib import Path


def payload(size: int, repeated: bool, seed: int) -> bytes:
    if repeated:
        pattern = (b"KetupaView-generated-listing-fixture-" + bytes([seed % 251]))
        return (pattern * ((size + len(pattern) - 1) // len(pattern)))[:size]
    return random.Random(seed).randbytes(size)


def write_fixture(root: Path, name: str, members: list[tuple[str, int]],
                  compression: int, level: int, repeated: bool) -> dict[str, object]:
    output = root / name
    if output.exists():
        raise FileExistsError(f"refusing to overwrite fixture: {output}")
    total_bytes = 0
    image_count = 0
    with zipfile.ZipFile(output, "x", compression=compression,
                         compresslevel=level if compression == zipfile.ZIP_DEFLATED else None,
                         allowZip64=True) as archive:
        for index, (kind, size) in enumerate(members):
            suffix = "png" if kind == "image" else "txt"
            directory = "pages" if kind == "image" else "metadata"
            entry_name = f"{directory}/entry_{index:06d}.{suffix}"
            info = zipfile.ZipInfo(entry_name, (2020, 1, 2, 3, 4, 6))
            info.compress_type = compression
            info.external_attr = 0o100644 << 16
            data = payload(size, repeated, index + 1)
            archive.writestr(info, data, compress_type=compression,
                             compresslevel=level if compression == zipfile.ZIP_DEFLATED else None)
            total_bytes += size
            image_count += kind == "image"
    return {
        "name": name,
        "archive_bytes": output.stat().st_size,
        "entries": len(members),
        "images": image_count,
        "uncompressed_bytes": total_bytes,
        "compression": "stored" if compression == zipfile.ZIP_STORED else f"deflate-{level}",
        "ordering": "images-first" if members and members[0][0] == "image" and
                    any(kind == "text" for kind, _ in members) else
                    "images-last" if members and members[0][0] == "text" and
                    any(kind == "image" for kind, _ in members) else "single-kind/interleaved",
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--large-count-only", action="store_true",
                        help="generate one stored CBZ fixture using the selected entry/payload sizes")
    parser.add_argument("--large-entries", type=int, default=512)
    parser.add_argument("--payload-bytes", type=int, default=262_144)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)

    matrix: list[dict[str, object]] = []
    stored = zipfile.ZIP_STORED
    deflated = zipfile.ZIP_DEFLATED

    if args.large_count_only:
        if args.large_entries < 1 or args.large_entries > 50_000 or args.payload_bytes < 1:
            parser.error("large fixture entry/payload size is outside the supported range")
        fixture_name = f"large_{args.large_entries}_stored_{args.payload_bytes}b.cbz"
        matrix.append(write_fixture(args.output, fixture_name,
                                    [("image", args.payload_bytes)
                                     for _ in range(args.large_entries)],
                                    stored, 0, False))
    else:
        matrix.append(write_fixture(args.output, "tiny_128_stored.cbz",
                                    [("image", 256) for _ in range(128)], stored, 0, False))
        matrix.append(write_fixture(args.output, "medium_1024_stored_random.zip",
                                    [("image", 8192) for _ in range(1024)], stored, 0, False))
        matrix.append(write_fixture(args.output, "medium_1024_deflate_random.zip",
                                    [("image", 8192) for _ in range(1024)], deflated, 6, False))
        matrix.append(write_fixture(args.output, "medium_1024_deflate_repeat.zip",
                                    [("image", 8192) for _ in range(1024)], deflated, 6, True))
        matrix.append(write_fixture(args.output, "many_10000_images_deflate.zip",
                                    [("image", 96) for _ in range(10_000)], deflated, 6, True))

        mixed = [("image", 96) if index % 2 == 0 else ("text", 96)
                 for index in range(10_000)]
        first = [item for item in mixed if item[0] == "image"] + \
                [item for item in mixed if item[0] == "text"]
        last = [item for item in mixed if item[0] == "text"] + \
               [item for item in mixed if item[0] == "image"]
        matrix.append(write_fixture(args.output, "many_10000_mixed_images_first.zip",
                                    first, stored, 0, True))
        matrix.append(write_fixture(args.output, "many_10000_mixed_images_last.zip",
                                    last, stored, 0, True))
        matrix.append(write_fixture(args.output, "large_256_stored_random.cbz",
                                    [("image", 262_144) for _ in range(256)], stored, 0, False))
        matrix.append(write_fixture(args.output, "large_256_deflate_random.cbz",
                                    [("image", 262_144) for _ in range(256)], deflated, 6, False))

    manifest = args.output / "fixture_manifest.csv"
    with manifest.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=matrix[0].keys())
        writer.writeheader()
        writer.writerows(matrix)
    for row in matrix:
        print(f"{row['name']}: {row['entries']} entries / {row['images']} images / "
              f"{row['archive_bytes']} archive bytes / {row['compression']} / {row['ordering']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
