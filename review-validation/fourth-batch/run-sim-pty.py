"""Run a stock or patched NuttX simulator on macOS and attach to its own PTY."""
import argparse
import os
from pathlib import Path
import re
import select
import stat
import subprocess
import time
import tty

parser = argparse.ArgumentParser()
parser.add_argument("image", type=Path)
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--patched", action="store_true")
mode.add_argument("--expect-buffered", action="store_true")
args = parser.parse_args()
assert not Path("/dev/ttyNXRSReview").exists(), "Reserved test name is occupied"
child = subprocess.Popen([str(args.image.resolve())],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, bufsize=0)
fd = child.stdout.fileno()
output = b""
peer = None
reply = b""

def read_until(predicate, seconds):
    global output
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        r, _, _ = select.select([fd], [], [], min(.2, max(0, end-time.monotonic())))
        if r:
            data = os.read(fd, 65536)
            if not data:
                break
            output += data
        if predicate(output):
            return True
    return False

try:
    assert read_until(lambda data: b"nsh>" in data, 15), "NSH did not start"
    output = b""
    child.stdin.write(b"hwcheck\n")
    child.stdin.flush()
    if args.patched:
        pattern = rb"/dev/ttyNXRSReview connected to pseudotty: (/dev/ttys[0-9A-Za-z]+)"
        assert read_until(lambda data: re.search(pattern, data), 5), "PTY announcement not visible"
        path = re.search(pattern, output).group(1).decode()
        assert stat.S_ISCHR(os.stat(path).st_mode)
        # The simulator allocated this endpoint during this test.
        peer = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(peer)
        os.write(peer, b"\x11\x42\x58\xa5")
        deadline = time.monotonic() + 5
        while len(reply) < 4 and time.monotonic() < deadline:
            r, _, _ = select.select([peer], [], [], .2)
            if r:
                try:
                    received = os.read(peer, 4-len(reply))
                except OSError:
                    break
                if not received:
                    break
                reply += received
        assert read_until(lambda data: b"SIM_PTY received=" in data and b"nsh>" in data, 6)
        assert b"SIM_PTY received=4 valid=1 sent=4" in output, output.decode(errors="replace")
        assert reply == b"\x5a\x04\x03\x02", reply.hex()
        print("SIM_PTY announcement=visible peer_reply=exact")
    elif args.expect_buffered:
        assert read_until(lambda data: b"SIM_PTY received=" in data and b"nsh>" in data, 6), output.decode(errors="replace")
        assert b"SIM_PTY received=0 valid=0 sent=-1" in output, output.decode(errors="replace")
        assert b"connected to pseudotty:" not in output, "PTY announcement unexpectedly visible"
        print("SIM_PTY announcement=buffered")
    else:
        assert read_until(lambda data: b"SIM_PTY open_errno=" in data and b"nsh>" in data, 6), output.decode(errors="replace")
        assert b"SIM_PTY open_errno=2" in output, output.decode(errors="replace")
    for line in output.decode(errors="replace").splitlines():
        if "SIM_PTY " in line or "connected to pseudotty" in line:
            print(line.strip())
finally:
    if peer is not None:
        os.close(peer)
    if child.poll() is None:
        child.terminate()
        try:
            child.wait(timeout=3)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()
