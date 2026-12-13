"""Windows-only local resource probe. Requires psutil. One fixed loopback server thread per client."""
import argparse
import csv
import ctypes
from http.server import BaseHTTPRequestHandler, HTTPServer, ThreadingHTTPServer
from pathlib import Path
import select
import subprocess
import sys
import threading
import time

import psutil


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.requests += 1
        body = b"72"
        if self.path.startswith("/alerts/"):
            body = b"1\nid72,high,Overload"
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def sample(p):
    with p.oneshot():
        return [p.memory_info().private, p.num_threads(), p.num_handles()]


class Service:
    """In the controls the same pipe supplies the next port in all four cells."""
    def __init__(self, mode, count):
        self.mode = mode
        self.count = count
        self.changed = mode in ("rotate", "rotate-threaded")
        self.factory = ThreadingHTTPServer if mode.endswith("-threaded") else HTTPServer
        self.feed = self.changed or mode in ("fixed", "fixed-threaded")
        self.server = self.listen()
        self.port = 0 if self.feed else self.server.server_port
        self.finished = 0
        self.lock = threading.Lock()

    def listen(self):
        server = self.factory(("127.0.0.1", 0), Handler)
        server.daemon_threads = False
        server.requests = 0
        return server

    def start(self, proc):
        def serve():
            if not self.feed:
                self.server.serve_forever()
                return
            for i in range(self.count):
                if i and self.changed:
                    self.server.server_close()
                    with self.lock:
                        self.finished += self.server.requests
                        self.server = self.listen()
                proc.stdin.write(f"{self.server.server_port}\n".encode())
                proc.stdin.flush()
                # A port already advertised to the client must survive the entire
                # idle phase. Only advance on accept, never on an idle timeout.
                while not select.select([self.server], [], [], 0.5)[0]:
                    if proc.poll() is not None:
                        return
                self.server.handle_request()

        self.thread = threading.Thread(target=serve, daemon=True)
        self.thread.start()

    @property
    def requests(self):
        with self.lock:
            return self.finished + self.server.requests

    def close(self):
        if not self.feed:
            self.server.shutdown()
        self.thread.join(12)
        self.server.server_close()


def observe(args, mode):
    path = args.output / mode
    path.mkdir(parents=True)
    count = 0 if mode.startswith("manual") else 3 * (args.cycles + 1) * args.unit
    server = Service(mode, count)
    exe = "client.exe" if mode in ("sync", "async") else "pages.exe"
    command = [str(args.bin / exe), mode, str(server.port), str(args.unit), str(args.cycles)]
    if args.events:
        command.append(str(path / "events.csv"))
    start = time.monotonic()
    duration = (args.cycles * 2 + 1) * args.unit
    with (path / "progress.log").open("w") as log, (path / "resources.csv").open("w", newline="") as out:
        proc = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.PIPE if server.feed else None)
        server.start(proc)
        client, control = psutil.Process(proc.pid), psutil.Process()
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.restype = ctypes.c_void_p
        handle = ctypes.c_void_p(kernel.OpenProcess(0x400, False, proc.pid))
        if not handle:
            proc.kill()
            raise ctypes.WinError(ctypes.get_last_error())
        gui = ctypes.windll.user32.GetGuiResources
        writer = csv.writer(out)
        writer.writerow(["second", "elapsed", "requests", "bytes", "threads", "handles", "gdi", "user",
                         "server_bytes", "server_threads", "server_handles"])
        try:
            for index in range(1, duration + 1):
                if proc.poll() is not None:
                    break
                time.sleep(max(0, start + index - 0.25 - time.monotonic()))
                if proc.poll() is not None:
                    break
                if index > args.unit and (index-1)//args.unit % 2 == 0 and index % 30 and index % args.unit:
                    continue
                writer.writerow([index, round(time.monotonic()-start, 3), server.requests, *sample(client),
                                 gui(handle, 0), gui(handle, 1), *sample(control)])
                out.flush()
            rc = proc.wait(timeout=30)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            kernel.CloseHandle(handle)
    server.close()
    print(mode, rc, server.requests, round(time.monotonic()-start, 2), flush=True)
    return int(rc != 0 or count != server.requests)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("bin", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("mode", nargs="+")
    parser.add_argument("--unit", type=int, default=120)
    parser.add_argument("--cycles", type=int, default=5)
    parser.add_argument("--events", action="store_true", help="also measure start/finish snapshots")
    args = parser.parse_args()
    if len(args.mode) == 1:
        return observe(args, args.mode[0])
    children = [subprocess.Popen([sys.executable, __file__, str(args.bin), str(args.output), mode,
                                  "--unit", str(args.unit), "--cycles", str(args.cycles)] + (["--events"] if args.events else []))
                for mode in args.mode]
    return max(child.wait() for child in children)


if __name__ == "__main__":
    sys.exit(main())
