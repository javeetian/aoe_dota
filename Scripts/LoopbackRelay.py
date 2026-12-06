"""Reproduce packet loss for one local packaged client without changing Windows networking."""

import argparse
from datetime import datetime, timezone
from pathlib import Path
import select
import socket


def udp_port(value):
    port = int(value)
    if not 1 <= port <= 65535:
        raise argparse.ArgumentTypeError("expected a UDP port from 1 to 65535")
    return port


def log(message):
    print(f"{datetime.now(timezone.utc).isoformat(timespec='milliseconds')} {message}", flush=True)


def relay(host_port, listen_port, pause_file):
    host = ("127.0.0.1", host_port)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as frontend:
        frontend.bind(("127.0.0.1", listen_port))
        peer = None
        backend = None
        paused = False
        dropped = [0, 0]
        log(f"READY client=127.0.0.1:{listen_port} host={host[0]}:{host_port}")
        try:
            while True:
                # Poll the switch even when idle. Drain and discard, never replay a backlog.
                readable, _, _ = select.select(
                    [frontend] if backend is None else [frontend, backend], [], [], 0.1
                )
                want_pause = pause_file.exists()
                if want_pause != paused:
                    paused = want_pause
                    if paused:
                        dropped = [0, 0]
                        log("PAUSED")
                    else:
                        log(f"RESUMED dropped_to_host={dropped[0]} dropped_to_client={dropped[1]}")
                for source in readable:
                    try:
                        data, sender = source.recvfrom(65535)
                    except ConnectionResetError:
                        # Windows may report ICMP when a timed-out client closes its UDP socket.
                        continue
                    if paused:
                        dropped[0 if source is frontend else 1] += 1
                    elif source is frontend:
                        if sender != peer:
                            # A new client socket is a fresh session. Do not send old server packets to it.
                            old_backend = backend
                            backend = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                            backend.bind(("127.0.0.1", 0))
                            backend.connect(host)
                            peer = sender
                            if old_backend is not None:
                                old_backend.close()
                            log(f"PEER client_port={peer[1]} host_side_port={backend.getsockname()[1]}")
                        backend.send(data)
                    elif source is backend:
                        frontend.sendto(data, peer)
        finally:
            if backend is not None:
                backend.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host_port", type=udp_port)
    parser.add_argument("listen_port", type=udp_port)
    parser.add_argument("pause_file", type=Path, help="drop packets both ways while this file exists")
    args = parser.parse_args()
    if args.host_port == args.listen_port:
        parser.error("host and relay must use different ports")
    try:
        relay(args.host_port, args.listen_port, args.pause_file)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
