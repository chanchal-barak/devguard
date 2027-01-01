from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import argparse
import json
import time

parser = argparse.ArgumentParser()

parser.add_argument("--port", type=int, default=8000)
parser.add_argument("--status", type=int, default=200)
parser.add_argument("--delay", type=float, default=0)
parser.add_argument("--ready-after", type=float, default=0)

args = parser.parse_args()

started_at = time.monotonic()


class HealthHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path not in ("/", "/health"):
            self.send_response(404)
            self.end_headers()
            return

        if args.delay > 0:
            time.sleep(args.delay)

        status = args.status

        if time.monotonic() - started_at < args.ready_after:
            status = 503

        body = json.dumps({
            "status": "healthy" if status == 200 else "unhealthy"
        }).encode()

        try:
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass


server = ThreadingHTTPServer(
    ("127.0.0.1", args.port),
    HealthHandler
)

print(f"Health server running on port {args.port}", flush=True)

try:
    server.serve_forever()
except KeyboardInterrupt:
    pass
finally:
    server.server_close()