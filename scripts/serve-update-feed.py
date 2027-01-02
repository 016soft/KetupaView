#!/usr/bin/env python3
"""Serve a local, GitHub-shaped KetupaView release for testing the updater.

KetupaView reads its newest release from GitHub's REST API. To test the whole
update (check, download, checksum, install, restart) before a real release
exists, serve packages from this machine and point an installed KetupaView at
them:

    python3 scripts/serve-update-feed.py --version 0.2.0 \\
        --windows-installer KetupaView-Setup.exe \\
        --linux-appimage KetupaView-x86_64.AppImage

    KETUPAVIEW_UPDATE_FEED_URL=http://127.0.0.1:8765/latest ./KetupaView-0.1.0.AppImage

The packages must really be version --version (the AppImage is run with
--version before it replaces the old one). Files get their release names
(scripts/publish-release.py PACKAGES) and a SHA256SUMS.txt. It listens on
127.0.0.1 only; KetupaView accepts plain http only from a loopback address.
`--force-update X.Y.Z` finds the served version too (/tags/vX.Y.Z).
--bad-checksum publishes a wrong SHA256SUMS.txt to test the refusal.
See docs/developer/self-update.md.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

# The release names of scripts/publish-release.py's PACKAGES table.
RELEASE_NAMES = {
    "windows_installer": "KetupaView-{version}-Windows-x64-Setup.exe",
    "linux_appimage": "KetupaView-{version}-Linux-x86_64.AppImage",
    "linux_appimage_legacy": "KetupaView-{version}-Linux-x86_64-Legacy.AppImage",
}
CHECKSUMS_NAME = "SHA256SUMS.txt"


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def build_release(version: str, files: dict[str, Path], base: str, bad_checksum: bool):
    """Returns (release JSON bytes, {URL path: (file path or bytes)})."""
    routes: dict[str, Path | bytes] = {}
    assets = []
    sums = []
    for index, (name, path) in enumerate(sorted(files.items()), start=1):
        digest = sha256_of(path)
        listed = ("0" * 64) if bad_checksum else digest
        sums.append(f"{listed}  {name}\n")
        routes[f"/download/{name}"] = path
        assets.append({
            "id": index, "name": name, "size": path.stat().st_size,
            "url": f"{base}/assets/{index}", "browser_download_url": f"{base}/download/{name}",
            # GitHub's own digest; a bad SHA256SUMS.txt then disagrees with it.
            "digest": f"sha256:{digest}",
        })
        routes[f"/assets/{index}"] = path
    checksums = "".join(sums).encode()
    routes[f"/download/{CHECKSUMS_NAME}"] = checksums
    assets.append({
        "id": 0, "name": CHECKSUMS_NAME, "size": len(checksums),
        "url": f"{base}/download/{CHECKSUMS_NAME}",
        "browser_download_url": f"{base}/download/{CHECKSUMS_NAME}",
    })
    release = {
        "tag_name": f"v{version}", "draft": False, "prerelease": False,
        "html_url": f"{base}/release",
        "body": f"Local test release {version}.\n\n<!-- build-info -->\nnot shown",
        "assets": assets,
    }
    return json.dumps(release, indent=2).encode(), routes


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--version", required=True, help="the version the packages really are (X.Y.Z)")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--bad-checksum", action="store_true")
    for key in RELEASE_NAMES:
        parser.add_argument(f"--{key.replace('_', '-')}", type=Path, metavar="FILE")
    arguments = parser.parse_args()
    if not re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", arguments.version):
        parser.error("--version must be MAJOR.MINOR.PATCH")
    files = {}
    for key, pattern in RELEASE_NAMES.items():
        path = getattr(arguments, key)
        if path is not None:
            if not path.is_file():
                parser.error(f"not a file: {path}")
            files[pattern.format(version=arguments.version)] = path.resolve()
    if not files:
        parser.error("give at least one package")

    base = f"http://127.0.0.1:{arguments.port}"
    release_json, routes = build_release(arguments.version, files, base, arguments.bad_checksum)

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):  # noqa: N802 (http.server's naming)
            if self.path in ("/latest", f"/tags/v{arguments.version}"):
                self._send(release_json, "application/json")
                return
            content = routes.get(self.path)
            if content is None:
                self.send_error(404)
            elif isinstance(content, bytes):
                self._send(content, "text/plain")
            else:
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(content.stat().st_size))
                self.end_headers()
                with content.open("rb") as stream:
                    while chunk := stream.read(1024 * 1024):
                        self.wfile.write(chunk)

        def _send(self, body: bytes, content_type: str):
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    server = ThreadingHTTPServer(("127.0.0.1", arguments.port), Handler)
    print(f"Serving KetupaView {arguments.version}: {', '.join(files)}")
    print(f"Start KetupaView with KETUPAVIEW_UPDATE_FEED_URL={base}/latest")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
