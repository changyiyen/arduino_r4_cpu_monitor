#!/usr/bin/env python3
"""
cpu_agent.py — Minimal CPU-load HTTP agent for the Arduino CPU monitor.

Responds to any GET request with a single integer (0–100) representing
the current CPU utilisation, then closes the connection.

Requirements
────────────
    pip install psutil          # Linux / macOS
    pip install psutil          # Windows (same command)

Usage
─────
    python3 cpu_agent.py                # listen on 0.0.0.0:9876
    python3 cpu_agent.py --port 9877   # custom port
    python3 cpu_agent.py --host 127.0.0.1  # bind to loopback only

Auto-start — Linux (systemd)
─────────────────────────────
    See cpu_agent.service in this directory.
    sudo cp cpu_agent.service /etc/systemd/system/
    sudo systemctl enable --now cpu_agent

Auto-start — Windows (Task Scheduler)
──────────────────────────────────────
    Open Task Scheduler → Create Task
      General  : Run whether user is logged on or not
                 Run with highest privileges
      Trigger  : At startup
      Action   : Program/script: C:\\path\\to\\python.exe
                 Arguments:      C:\\path\\to\\cpu_agent.py
    (Or use NSSM — https://nssm.cc — to wrap it as a proper Windows service.)
"""

import argparse
import logging
import socket
from http.server import BaseHTTPRequestHandler, HTTPServer

try:
    import psutil
except ImportError:
    raise SystemExit(
        "psutil is required but not installed.\n"
        "Run:  pip install psutil"
    )


class CPUHandler(BaseHTTPRequestHandler):
    """Serves the current CPU load as a plain-text integer on any GET request."""

    # Sampling interval in seconds; 0.5 s gives a responsive but accurate reading.
    SAMPLE_INTERVAL = 0.5

    def do_GET(self):
        load = int(psutil.cpu_percent(interval=self.SAMPLE_INTERVAL))
        body = str(load).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        # HTTP/1.0 semantics: close after each response (matches the Arduino sketch)
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    # Suppress per-request access logs; errors still appear on stderr.
    def log_message(self, fmt, *args):
        pass

    def log_error(self, fmt, *args):
        logging.warning(fmt, *args)


def main():
    parser = argparse.ArgumentParser(
        description="CPU load HTTP agent for Arduino CPU monitor"
    )
    parser.add_argument(
        "--host", default="0.0.0.0",
        help="Interface to bind (default: 0.0.0.0 — all interfaces)"
    )
    parser.add_argument(
        "--port", type=int, default=9876,
        help="TCP port to listen on (default: 9876)"
    )
    args = parser.parse_args()

    logging.basicConfig(
        level=logging.INFO,
        format="%(asctime)s  %(levelname)-8s  %(message)s",
        datefmt="%Y-%m-%d %H:%M:%S",
    )

    # Resolve and display the actual bind address for confirmation
    display_host = args.host if args.host != "0.0.0.0" else socket.gethostname()
    logging.info("CPU agent starting — http://%s:%d/", display_host, args.port)
    logging.info("Press Ctrl-C to stop.")

    server = HTTPServer((args.host, args.port), CPUHandler)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        logging.info("Shutting down.")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
