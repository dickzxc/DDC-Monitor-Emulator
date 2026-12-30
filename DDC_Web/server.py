#!/usr/bin/env python3
"""Tiny localhost static server for the DDC Studio web UI.

Web Serial requires a secure context.  Serving over http://localhost is
treated as secure by Chromium-based browsers, while file:// support varies.
"""

from __future__ import annotations

import http.server
import os
import socketserver
import webbrowser
from pathlib import Path

PORT = 8000


class Handler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self) -> None:
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


def main() -> int:
    root = Path(__file__).resolve().parent
    os.chdir(root)
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.TCPServer(("127.0.0.1", PORT), Handler) as server:
        url = f"http://localhost:{PORT}/"
        print(f"DDC Studio: {url}")
        print("Press Ctrl+C to stop the server.")
        try:
            webbrowser.open(url)
        except Exception:
            pass
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print("\nStopped.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
