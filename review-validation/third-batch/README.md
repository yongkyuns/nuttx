# Third batch: UDP, Pico radio setup and NSH

Reproduce three small independent correctness fixes on a Pico 2 W. The same source revisions and effective configuration are used for both images. The stock build has only the test application and one-shot radio setup error fixture. The candidate applies the three production patches first. Each fork draft contains just its own change; the fixtures remain here.

Source revisions, exact source file hashes before and after each production patch, and draft heads are in [cases.json](cases.json).

## Build the test firmware

Use the original [Pico 2 W validation prerequisites and pinned CYW43439 binary](../README.md#pico-2-w-rp2350). The measurement uses Arm GNU GCC 16.2.0 on arm64 macOS. Use fresh work directories with NuttX and Apps side by side. Check out the following exact revisions.

- Apache NuttX: `ea17c68998b07d616f6c62e484ae239403220265`
- NuttX Apps: `88cbf7b8225c5a711d5b06995b4493555fcc1253`

Set `WAVE` to the directory containing this document and `KIT` to its parent. For the candidate only, apply the three archived patches.

```sh
git -C nuttx apply "$WAVE/patches/nuttx/udp-zero-length.patch"
git -C nuttx apply "$WAVE/patches/nuttx/rp23xx-cyw-errno.patch"
git -C apps apply "$WAVE/patches/nuttx-apps/nsh-dmesg-options.patch"
```

Install the same test-only fixture for both builds.

```sh
cp "$WAVE/hwcheck.c" apps/examples/hello/hello_main.c
python3 "$WAVE/instrument-cyw-setup.py" nuttx
cd nuttx
tools/configure.sh -l -a ../apps raspberrypi-pico-2-w:telnet KCONFIG_OLDDEFCONFIG=olddefconfig
python3 - "$KIT/pico.config" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
s = s.replace("@CYW43439_FIRMWARE@", str(Path("../cyw43439.bin").resolve()))
s = s.replace("CONFIG_SYSLOG_MAX_CHANNELS=1", "CONFIG_SYSLOG_MAX_CHANNELS=2")
s = s.replace("# CONFIG_RAMLOG is not set",
              "CONFIG_RAMLOG=y\nCONFIG_RAMLOG_SYSLOG=y\n"
              "CONFIG_RAMLOG_NONBLOCKING=y\nCONFIG_RAMLOG_BUFSIZE=4096")
Path(".config").write_text(s)
PY
make olddefconfig KCONFIG_OLDDEFCONFIG=olddefconfig
make -j4
```

Use the first kit's flash backup, verification, load and restore procedure. Pin the spare board's USB identity before writing. Save the test image and effective config locally. Both variants use 4 KiB RAMLOG, USB CDC NSH, loopback and the physical CYW43439.

## Run the checks

Install PySerial on the host. Run the test script against the booted board over USB CDC before Wi-Fi association.

```sh
python3 "$WAVE/run-fixture.py" <pico-cdc-port>
```

The script performs six alternating `dmesg -C` and `dmesg -c` tests using unique markers written to the actual RAM log device. It checks each exit status, whether the marker was printed, and whether it remains in the log. The UDP loopback test repeats the following four cases three times using the native socket API: queued zero-length blocking read, queued one-byte read, queued zero-length nonblocking read, and empty nonblocking read. A readiness poll before each queued receive ensures the datagram has reached the socket. The receive timeout bounds the stock failure. The Pico setup test uses a one-shot `-EIO` from the controller initialization boundary while running the actual RP2350 setup wrapper. The next initialization calls the real driver, then the radio workload verifies ordinary hardware operation.

Follow the first kit's [local Wi-Fi association commands](../README.md#pico-2-w-rp2350) using your private lab credentials. After DHCP completes, run the same UDP cases from a Mac on the same network.

```sh
python3 "$WAVE/run-fixture.py" <pico-cdc-port> --peer <mac-ip> <pico-ip>
```

This sends ordinary UDP datagrams to the owned board. The script waits for each board readiness marker before sending; the zero-length packet and one-byte packet are independently supplied by the host. For an additional compatibility check, ping the Mac from the board and the board from the Mac before and after the UDP case. Restore the original full flash backup, verify it byte-for-byte and confirm the original firmware boots.

## Recorded results

| Case | Stock | Patched |
|---|---|---|
| UDP, loopback 12 cases | 9/12; 3 queued empty blocking reads timed out | 12/12 |
| UDP, actual CYW43439 peer 12 cases | 9/12; same 3 timeouts | 12/12 |
| Repeat radio UDP cases | 9/12 | 12/12 |
| Repeat pings, both directions before and after UDP | 20/20 | 20/20 |
| Six repeated dmesg operations | 0/6 | 6/6 |
| Controlled CYW43439 setup error | NULL, errno=-5, caller result=+5 | NULL, errno=5, caller result=-5 |

The UDP test observes real queued datagrams, including sender metadata and the one-byte payload. The corrected queued empty blocking receives report 0 ms at the system clock resolution, versus 410 ms on stock. The radio setup error is intentionally injected at driver initialization; a naturally occurring chip setup fault was not required. No test instrumentation accompanies the production patches. In the first radio run the final Pico-to-Mac ping count was 5/5 stock and 0/5 patched. On the matched repeat with bidirectional pings before and after the same UDP workload, both returned 20/20 and reproduced the UDP before/after result. The initial ping loss did not recur; its cause remains unknown.

Full-file nxstyle passed for all four candidate source files. Three existing formatting issues in the CYW43439 source were corrected as part of that draft. The dmesg proposal isolates argument parsing and help text from the separate downstream read-error handling change.

See [recorded output and build hashes](results.txt) for both hardware campaigns.
