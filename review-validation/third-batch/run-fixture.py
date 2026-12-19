"""Run the review fixture against an already flashed test board."""
import argparse
import re
import socket
import time
import serial


def send_command(port, command):
    port.reset_input_buffer()
    for byte in (command + "\r").encode():
        port.write(bytes([byte]))
        time.sleep(0.005)


def command(port, command_text, timeout=35):
    send_command(port, command_text)
    data = b""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        data += port.read(max(1, min(port.in_waiting, 4096)))
        if b"nsh>" in data:
            return data.decode(errors="replace")
    raise RuntimeError("Shell command timed out: " + command_text)


def status(port):
    output = command(port, "echo $?")
    match = re.search(r"(?m)^\s*([0-9]+)\s*(?:\x1b\[K)?\r?$", output)
    if match is None:
        raise RuntimeError("No exit status")
    return int(match.group(1))


def check(port, command_text, prefixes):
    output = command(port, command_text)
    for line in output.splitlines():
        if line.startswith(prefixes):
            print(line)
    result = status(port)
    print(f"CHECK {command_text} exit={result}")
    return result == 0


def dmesg(port):
    successes = 0
    for index, flag in enumerate(("-C", "-c") * 3):
        marker = f"WAVE3_DMESG_{index}"
        command(port, "hwcheck log " + marker)
        written = status(port)
        printed = marker in command(port, "dmesg " + flag)
        result = status(port)
        remains = marker in command(port, "dmesg")
        following = status(port)
        passed = (written == result == following == 0 and not remains
                  and printed == (flag == "-c"))
        successes += passed
        print(f"DMESG flag={flag} write={written} exit={result} "
              f"printed={int(printed)} remains={int(remains)} pass={int(passed)}")
    return successes == 6


def udp_peer(port, host, device):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
        peer.bind((host, 0))
        send_command(port, "hwcheck udp-peer 43210")
        deadline = time.monotonic() + 40
        data = b""
        requests = 0
        while time.monotonic() < deadline:
            data += port.read(max(1, min(port.in_waiting, 4096)))
            while b"\n" in data:
                line, data = data.split(b"\n", 1)
                line = line.decode(errors="replace").strip()
                ready = re.fullmatch(r"UDP_READY round=(\d+) case=(\S+)", line)
                if ready:
                    label = ready.group(2)
                    if label != "empty-nonblocking":
                        packet = b"\x5a" if label == "data-blocking" else b""
                        peer.sendto(packet, (device, 43210))
                    requests += 1
                elif line.startswith(("UDP_RESULT", "UDP_SUMMARY")):
                    print(line)
            if b"nsh>" in data:
                result = status(port)
                print(f"UDP_PEER requests={requests}/12 exit={result}")
                return requests == 12 and result == 0
        raise RuntimeError("UDP peer test timed out")


parser = argparse.ArgumentParser()
parser.add_argument("port", help="USB CDC serial device of the spare Pico")
parser.add_argument("--peer", nargs=2, metavar=("MAC_IP", "PICO_IP"),
                    help="Run the radio case after Wi-Fi association")
args = parser.parse_args()
with serial.Serial(args.port, 115200, timeout=0.15, write_timeout=1,
                   exclusive=True) as port:
    port.dtr = True
    time.sleep(0.5)
    port.write(b"\r\r")
    time.sleep(0.3)
    if args.peer:
        passed = udp_peer(port, *args.peer)
    else:
        results = [
            check(port, "hwcheck errno", ("CYW_SETUP",)),
            dmesg(port),
            check(port, "hwcheck udp-local", ("UDP_RESULT", "UDP_SUMMARY", "UDP_SEND")),
        ]
        passed = all(results)
raise SystemExit(0 if passed else 1)
