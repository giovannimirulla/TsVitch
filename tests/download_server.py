"""Test server for download_tests: serves the same pseudo video in several, sometimes hostile, ways."""
import re
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DATA = bytes((i * 7 + i // 251) % 256 for i in range(1_000_000))


class Handler(BaseHTTPRequestHandler):
    busy = 1  # requests that /busy refuses

    def log_message(self, *args):
        pass

    def do_GET(self):
        path = self.path.split("?")[0]
        if path.startswith("/redirect"):
            self.send_response(302)
            self.send_header("Location", "/fast.mkv")
            self.end_headers()
            return
        if path.startswith("/missing"):
            self.send_error(404)
            return
        if path.startswith("/busy") and Handler.busy > 0:
            Handler.busy -= 1
            self.send_error(403)
            return
        if path.startswith("/huge"):
            self.send_response(200)
            self.send_header("Content-Length", str(1 << 60))
            self.end_headers()
            self.wfile.write(DATA)
            return

        start = 0
        match = re.match(r"bytes=(\d+)-", self.headers.get("Range", ""))
        if match and not path.startswith("/norange"):
            start = int(match.group(1))
            if start >= len(DATA):
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{len(DATA)}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{len(DATA) - 1}/{len(DATA)}")
        else:
            self.send_response(200)
        self.send_header("Content-Type", "text/html" if path.startswith("/html") else "video/mp4")
        self.send_header("Content-Length", str(len(DATA) - start))
        self.end_headers()

        end = min(len(DATA), start + 400_000) if path.startswith("/drop") else len(DATA)
        slow = path.startswith(("/slow", "/norange"))
        try:
            for position in range(start, end, 20_000):
                self.wfile.write(DATA[position:min(end, position + 20_000)])
                if slow:
                    time.sleep(0.03)
        except (BrokenPipeError, ConnectionResetError):
            pass


server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()
sys.exit(subprocess.call([sys.argv[1], f"http://127.0.0.1:{server.server_port}"]))
