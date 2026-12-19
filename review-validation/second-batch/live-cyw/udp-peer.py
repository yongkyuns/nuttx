"""Count ordinary local UDP datagrams from the spare test board."""
import argparse
import socket
import struct
import time

p = argparse.ArgumentParser()
p.add_argument("host")
p.add_argument("device")
p.add_argument("port", type=int)
p.add_argument("count", type=int)
p.add_argument("size", type=int)
args = p.parse_args()
seen = set()
invalid = 0
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
    peer.bind((args.host, args.port))
    peer.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1024 * 1024)
    peer.settimeout(0.5)
    print("Ready; run hwcheck send on the board.", flush=True)
    deadline = time.monotonic() + 90
    try:
        while time.monotonic() < deadline and len(seen) < args.count:
            try:
                data, endpoint = peer.recvfrom(2048)
            except socket.timeout:
                continue
            if endpoint[0] != args.device:
                continue
            if len(data) != args.size or len(data) < 4 or data[4:] != b"\x5a" * (args.size - 4):
                invalid += 1
                continue
            sequence = struct.unpack("!I", data[:4])[0]
            if sequence >= args.count:
                invalid += 1
            else:
                seen.add(sequence)
    except KeyboardInterrupt:
        pass
print(f"UDP local receiver distinct={len(seen)}/{args.count} invalid={invalid} bytes={args.size}")
