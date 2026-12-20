"""Run the compiled Qt collection test against a disposable Unix HTTP fixture."""
from http.server import BaseHTTPRequestHandler
import json
import os
from pathlib import Path
from socketserver import UnixStreamServer
import subprocess
import sys
import tempfile
import threading


def main(binary):
    candidate = {"design": {"name": "native", "a": "a", "b": "b", "weight": .5},
                 "locales": ["en"]}
    calls = []

    class Handler(BaseHTTPRequestHandler):
        def address_string(self):
            return "local-fixture"

        def do_POST(self):
            body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            action = body.get("action")
            calls.append((self.path, action))
            if self.path.endswith("/discover"):
                value = {"candidates": [candidate], "language": "en", "text": "hello"}
            else:
                entries = [] if action == "remove" else [candidate]
                value = {"collection": body.get("collection") or "collection.json",
                         "count": len(entries), "entries": entries}
            data = json.dumps(value).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

    with tempfile.TemporaryDirectory(prefix="scylla-route-") as temp:
        socket = str(Path(temp) / "sock")
        with UnixStreamServer(socket, Handler) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                subprocess.run([binary, socket], check=True, timeout=25,
                               env={**os.environ, "QT_QPA_PLATFORM": "offscreen",
                                    "XDG_CONFIG_HOME": temp})
            finally:
                server.shutdown()
                thread.join()
    assert [action for _, action in calls] == [None, None, "rename", None, "remove"], calls


if __name__ == "__main__":
    main(sys.argv[1])
