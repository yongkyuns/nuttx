# Second batch — isolated and physical before/after validation

This batch contains five independent NuttX fixes. It uses the same receiving revision, toolchains and target configs as the [first validation kit](../README.md). [cases.json](cases.json) pins each fork head and original/patched source blob hashes. The stock images use the unmodified receiving source. The Pico candidate contains the two BCMF fixes; the CoreS3 candidate contains the two Bluetooth fixes. The Mac archive test runs the actual simulator archive helper on the native host.

| Case | Stock | Patched |
|---|---|---|
| BCMF disabled encoding | Valid explicit clear returns EINVAL; staged state retained | Clear succeeds; staged state erased |
| BCMF gSPI receive ownership | Test-only credit update cases fail or retain buffers | All valid updates release their buffers |
| ATT Write Command | 9/9 real commands include two extra handle bytes | 9/9 deliver exact values |
| Bluetooth disconnect reason | No observer field; event observed 3/3 | Observer receives matching reason 3/3 |
| macOS simulator archive | 2 members, linked old value 7 | 1 member, linked new value 11 |

## Isolated host regression

Check out the exact upstream NuttX and apps sources as described in the [first kit](../README.md#get-the-source). Set `WAVE="$KIT/second-batch"`. On macOS 27.0.1 arm64 with Apple Clang 21.0.0, run:

```sh
python3 "$WAVE/host-check.py" nuttx
```

The runner checks every source blob, applies each archived one-file or two-file fix independently in a temporary tree, compiles the extracted native functions with AddressSanitizer and UndefinedBehaviorSanitizer, and verifies the stock and patched outcomes. Pass a case slug from `cases.json` as an optional second argument. Its [recorded output](host-results.txt) contains five passes. The archive check specifically requires a macOS host; it runs the stock and corrected archive scripts twice with a rebuilt C object and links a program against each archive.

## Pico 2 W hardware test

Starting with clean pinned source copies, apply these two patches only for the patched build:

```sh
git -C nuttx apply "$WAVE/patches/nuttx/bcmf-disabled-encoding.patch"
git -C nuttx apply "$WAVE/patches/nuttx/bcmf-gspi-rx-ownership.patch"
```

Instead of the original kit's Hello example fixture, install the following. Use the first kit's pinned radio asset and [Pico config/build/restore instructions](../README.md#pico-2-w-rp2350) (Arm GNU GCC 16.2.0). The first kit's DHCP test entry point is unnecessary for this run.

```sh
cp "$WAVE/pico-hwcheck.c" apps/examples/hello/hello_main.c
cp "$WAVE/gspi-fixture.c" apps/examples/hello/gspi-fixture.c
python3 "$WAVE/extract-fixtures.py" nuttx apps/examples/hello
python3 - <<'PY'
from pathlib import Path
p=Path("apps/examples/hello/Makefile")
s=p.read_text().replace("include $(APPDIR)/Application.mk", """ifeq ($(CONFIG_ARCH_CHIP_RP23XX),y)
CSRCS += gspi-fixture.c
CFLAGS += -DSECOND_BATCH_TARGET
endif

include $(APPDIR)/Application.mk""")
p.write_text(s)
PY
```

Build both variants with the same effective config. Back up and verify the spare board's original flash before flashing either image.

In NuttShell, run:

```text
ifup wlan0
hwcheck encoding
echo $?
hwcheck gspi
echo $?
```

The encoding exercise stages a fixed test key without attempting association and sends the explicit disabled encoding request to the actual BCMF driver via its socket ioctl. The valid clear fails on stock with EINVAL and succeeds on the patched image; a NONE request without the disabled flag remains rejected. The isolated host test additionally checks staged-state erasure.

The gSPI test runs the actual driver receive logic compiled for the RP2350 with a deterministic local test frame pool and emulated gSPI I/O. Sixteen valid header-only and sixteen transport-padded credit updates exercise consumption, credit progression and cleanup. A bounded local error-path control verifies the buffer ownership rule. The patched calls all succeed for valid updates, return their buffers, and release the error-path buffer. The controlled unit workload is separate from radio transport.

Run the [ordinary Wi-Fi workload](../README.md#pico-2-w-rp2350) after these checks (the interface is already up), using a private lab network and local peer. It verifies the real CYW43439 still scans, associates with WPA2, obtains a lease, and exchanges ICMP traffic. Stock returned 39/40 pings, patched 40/40. This is a compatibility check. An actual open-access-point association remains additional coverage. See the [separate native CYW43439 test](live-cyw/README.md) for the matched #11-only paced and burst workloads. Natural standalone credit updates were not observed.

[Physical Pico output](pico-results.txt).

## CoreS3 hardware test

Starting with clean pinned source copies, apply these two patches only for the patched build:

```sh
git -C nuttx apply "$WAVE/patches/nuttx/bluetooth-disconnect-reason.patch"
git -C nuttx apply "$WAVE/patches/nuttx/bluetooth-write-command.patch"
```

Use the [CoreS3 build, toolchain and flash instructions](../README.md#cores3-esp32-s3) (Xtensa ESP GCC 16.2.0), with the identical first-kit config. Install the native GATT application and the test-only controller event observer hook on both temporary trees. The hook records the actual successful controller event's reason immediately before callbacks and is not part of either production diff.

```sh
cp "$WAVE/ble-hwcheck.c" apps/examples/hello/hello_main.c
python3 "$WAVE/instrument-reason.py" nuttx apps/examples/hello
python3 - <<'PY'
from pathlib import Path
p=Path("apps/examples/hello/Makefile")
s=p.read_text().replace("include $(APPDIR)/Application.mk", """ifeq ($(CONFIG_WIRELESS_BLUETOOTH_HOST),y)
CFLAGS += -I$(TOPDIR)/wireless/bluetooth
endif

include $(APPDIR)/Application.mk""")
p.write_text(s)
PY
swiftc "$WAVE/ble-peer.swift" -o ble-peer
```

After booting each image, run `hwcheck ble` in NuttShell. Run `./ble-peer` on the Mac. The native CoreBluetooth peer discovers the test-only service, connects three times, sends three ordinary Write Requests and three ordinary Write Commands per connection (1, 3 and 20 value bytes), verifies a read marker before disconnecting, and then reconnects. Run `hwcheck status` on the board after the peer finishes.

| Physical result | Stock | Patched |
|---|---:|---:|
| Valid Write Request values | 9/9 | 9/9 |
| Exact Write Command values | 0/9 | 9/9 |
| Commands containing two extra handle bytes | 9 | 0 |
| Connections and controller disconnect events | 3/3 | 3/3 |
| Callback reason matches controller event | Field absent | 3/3 |
| New peripheral connection slots initialized with zero reason | Field absent | 3/3 |

The isolated disconnect test also covers failed events and unknown handles without real radio input. It checks observer ordering for every possible one-byte reason in a local model. [Physical CoreS3 output](cores3-results.txt).

Both original full flash contents were restored and verified after the physical campaign. The fork's review branches each contain only the named production change. The test-only app, extracted functions, peer, and observer hook live in this review kit. Human sign-off and upstream review remain pending.
