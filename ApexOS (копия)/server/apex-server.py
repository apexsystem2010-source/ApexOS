#!/usr/bin/env python3
"""
ApexOS package server - the "internet" for ApexOS 2.

Run it on the HOST machine (CachyOS), not inside ApexOS:
    python3 server/apex-server.py

ApexOS in QEMU sees the host as 10.0.2.2 (QEMU user networking) and
talks to this HTTP server over the minimal TCP stack in drivers/net.c.

Endpoints used by the OS:
    GET /                  human-readable index
    GET /hello.txt         connectivity test
    GET /index             catalogue lines: name|version|description
    GET /pkg/<name>        package body (ApexOS keeps max 4 KiB)
    GET /api/packages      JSON catalogue (browsers, curl)
    GET /api/status        JSON server status
"""
import json
import os
import socket
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.abspath(__file__))
PKG_DIR = os.path.join(ROOT, "packages")
os.makedirs(PKG_DIR, exist_ok=True)

PACKAGES = [
    ("hello", "1.0", "Hello world demo package"),
    ("fetch", "2.0", "ApexOS system information utility"),
    ("sysinfo", "1.1", "CPU, memory and filesystem report"),
    ("netcheck", "1.0", "Ping/HTTP connectivity check script"),
    ("notes", "1.2", "Sample text notes for ApexDE"),
    ("snake", "2.0", "Classic snake (bundled in kernel)"),
    ("pong", "1.0", "Two-paddle pong (bundled in kernel)"),
    ("readme", "1.0", "About ApexOS 2.0"),
]


def ensure_packages():
    bodies = {
        "hello": "# hello 1.0\nHello from the ApexOS package server!\n",
        "fetch": "# fetch 2.0\nRun 'fetch' in the shell for system info.\n",
        "sysinfo": "# sysinfo 1.1\ncpuinfo\nmeminfo\nuptime\nifconfig\n",
        "netcheck": "# netcheck 1.0\nping 10.0.2.2\nwget http://10.0.2.2:8080/hello.txt /hello.txt\n",
        "notes": "# notes 1.2\nShopping:\n- RAM 64 GiB\n- NVMe 2 TiB\n- Mechanical keyboard\n",
        "snake": "# snake 2.0\nBundled: type 'snake' in the shell.\n",
        "pong": "# pong 1.0\nBundled: type 'pong' in the shell.\n",
        "readme": "# ApexOS 2.0\nA small x86_64 hobby OS: VGA TUI, RAM-FS, e1000 networking, ApexDE.\n",
    }
    for name, _ver, _desc in PACKAGES:
        path = os.path.join(PKG_DIR, name)
        if not os.path.exists(path):
            with open(path, "w", encoding="utf-8") as fh:
                fh.write(bodies.get(name, f"# {name}\n"))
    index = "".join(f"{n:<15} {v:<5} {d}\n" for n, v, d in PACKAGES)
    with open(os.path.join(PKG_DIR, "index"), "w", encoding="utf-8") as fh:
        fh.write(index)


START = time.time()


class Handler(BaseHTTPRequestHandler):
    server_version = "ApexPackageServer/1.0"
    protocol_version = "HTTP/1.0"

    def log_message(self, fmt, *args):
        print(f"[{self.client_address[0]}] {fmt % args}")

    def _send(self, code, body, ctype="text/plain; charset=utf-8"):
        data = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = self.path.split("?", 1)[0]
        if path in ("/", "/index.html"):
            return self._send(200, INDEX_HTML, "text/html; charset=utf-8")
        if path == "/hello.txt":
            return self._send(200, "Hello from ApexOS server!\n")
        if path == "/index":
            with open(os.path.join(PKG_DIR, "index"), encoding="utf-8") as fh:
                return self._send(200, fh.read())
        if path.startswith("/pkg/"):
            name = path[5:].strip("/")
            if not name.replace("-", "").replace("_", "").isalnum():
                return self._send(400, "bad package name\n")
            full = os.path.join(PKG_DIR, name)
            if not os.path.isfile(full):
                return self._send(404, f"package {name} not found\n")
            with open(full, "rb") as fh:
                return self._send(200, fh.read())
        if path == "/api/packages":
            payload = {"packages": [{"name": n, "version": v, "description": d} for n, v, d in PACKAGES]}
            return self._send(200, json.dumps(payload, indent=2), "application/json")
        if path == "/api/status":
            payload = {"os": "ApexOS 2.0", "uptime_s": round(time.time() - START),
                       "packages": len(PACKAGES), "host": socket.gethostname()}
            return self._send(200, json.dumps(payload, indent=2), "application/json")
        return self._send(404, "not found\n")


INDEX_HTML = """<!doctype html><meta charset=utf-8><title>ApexOS package server</title>
<style>body{font:16px system-ui;margin:40px auto;max-width:720px;background:#101820;color:#eef}
code{background:#1b2836;padding:2px 6px;border-radius:4px}a{color:#4fc3f7}</style>
<h1>ApexOS 2.0 package server</h1>
<p>Catalog: <a href="/index">/index</a> &middot; JSON: <a href="/api/packages">/api/packages</a>
 &middot; status: <a href="/api/status">/api/status</a></p>
<pre>apex:/$ apm list
apex:/$ apm install notes
apex:/$ wget http://10.0.2.2:8080/hello.txt /hello.txt</pre>
<p>In QEMU the guest reaches this server at <code>10.0.2.2:8080</code>.</p>
"""


def main():
    ensure_packages()
    host = os.environ.get("APEX_HOST", "0.0.0.0")
    port = int(os.environ.get("APEX_PORT", "8080"))
    srv = ThreadingHTTPServer((host, port), Handler)
    print(f"ApexOS package server on http://{host}:{port}  (QEMU guest: http://10.0.2.2:{port})")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        print("\nbye")


if __name__ == "__main__":
    threading.current_thread().name = "apex-http"
    main()
