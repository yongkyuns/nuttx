# Reproduce and verify the eight upstream drafts

This kit lets reviewers repeat the before/after tests on original NuttX sources. Use the host tests for an individual patch and the target tests for physical behavior. The hardware measurements used all eight patches together, with the same fixture and effective configuration on each image. The raw source fixes are saved in `patches/`, and [cases.json](cases.json) records their exact draft heads and source-blob hashes.

## Get the source

Retrieve the validation kit from the review branch of the NuttX fork and set `KIT` in your shell. Use a fresh, disposable working directory, with the NuttX and apps trees side by side. Install Git, Python 3, Clang for the host regressions, GNU Make and usual NuttX build prerequisites including Kconfig tools. On macOS, put GNU Make/POSIX build tools on PATH under their standard command names.

```sh
git clone --depth=1 --branch review/hardware-validation-2026-12-19 https://github.com/yongkyuns/nuttx.git validation-kit
KIT="$(cd validation-kit/review-validation && pwd)"
mkdir lab
cd lab
```

```sh
git init nuttx
git -C nuttx fetch --depth=1 https://github.com/apache/nuttx.git cb51e9f947db5a949cd48bb80871869a8f9665a0
git -C nuttx checkout --detach FETCH_HEAD
git init apps
git -C apps fetch --depth=1 https://github.com/apache/nuttx-apps.git 88cbf7b8225c5a711d5b06995b4493555fcc1253
git -C apps checkout --detach FETCH_HEAD
```

## Host regression tests

The isolated runner uses the existing NXRS tests and compiler fixtures at the pinned revision. It checks the original and patched source blob hashes before exercising each patch in isolation.

```sh
git init nxrs
git -C nxrs fetch --depth=1 https://github.com/yongkyuns/nxrs.git 51ca76026a5fcfb59a76e2be63febd8843b2a3f6
python3 "$KIT/host-check.py" nuttx apps nxrs
```

All eight tests should report OK. To run one, append `--case <slug>` from [cases.json](cases.json). For #3 in particular, use `--case rp23xx-pio-rx-count`: the host instruction model checks 36 receive-length cases. The original PIO program samples one extra bit and the corrected setup matches the expected count. The direct RP2350 sample-count test below now verifies the extra sample on silicon.

## Build the hardware test images

Choose the Pico 2 W or CoreS3 configuration below. Build the stock image first from the clean pinned source trees. For the patched image, repeat from the same clean source revisions and apply the following patches **before** installing the test fixtures. To examine a single fix, use only its patch where the other prerequisites are available. The recorded hardware comparison uses all eight.

```sh
for patch in "$KIT"/patches/nuttx/*.patch; do git -C nuttx apply "$patch"; done
for patch in "$KIT"/patches/apps/*.patch; do git -C apps apply "$patch"; done
```

For either image, install the same test-only native app and DHCP parser entry point. The additional include directories are for the private RP23xx PIO/DMA calls. Apply this setup once per fresh checkout.

```sh
cp "$KIT/hwcheck.c" apps/examples/hello/hello_main.c
cat "$KIT/dhcp-fixture.c" >> apps/netutils/dhcpc/dhcpc.c
python3 - <<'PY'
from pathlib import Path
path = Path("apps/examples/hello/Makefile")
text = path.read_text()
marker = "include $(APPDIR)/Application.mk"
assert text.count(marker) == 1
path.write_text(text.replace(marker, """ifeq ($(CONFIG_ARCH_CHIP_RP23XX),y)
CFLAGS += -I$(TOPDIR)/arch/arm/src/rp23xx -I$(TOPDIR)/arch/arm/src/common -I$(TOPDIR)/arch/arm/src/armv8-m
endif

""" + marker))
PY
```

### Pico 2 W (RP2350)

Use Arm GNU GCC 16.2.0, the same version used in the measurement. Obtain the pinned CYW43439 Wi-Fi image from its original driver release.

```sh
curl -fL -o cyw43439.h https://raw.githubusercontent.com/georgerobotics/cyw43-driver/055d64274b014dd7b1c2fc94d26e8a18face7124/firmware/w43439A0_7_95_49_00_combined.h
python3 - <<'PY'
from pathlib import Path
import hashlib
import re
header = Path("cyw43439.h").read_bytes()
assert hashlib.sha256(header).hexdigest() == "120bb63db1c5cf42cd44cf9a057d6f14601038a9413badf5a3b737f6552bc9ea"
match = re.search(rb"unsigned char w43439A0_7_95_49_00_combined\[\] CYW43_RESOURCE_ATTRIBUTE = \{(.*?)\n\};", header, re.S)
assert match
data = bytes(int(x, 16) for x in re.findall(rb"0x([0-9a-fA-F]{2})", match[1]))
assert hashlib.sha256(data).hexdigest() == "95fec95d0bdbe59ab0906cfc4f56d9dbea089fe5f8f668650d2d5c160ccc0c81"
Path("cyw43439.bin").write_bytes(data)
PY
cd nuttx
tools/configure.sh -l -a ../apps raspberrypi-pico-2-w:telnet KCONFIG_OLDDEFCONFIG=olddefconfig
python3 - "$KIT/pico.config" <<'PY'
from pathlib import Path
import sys
config = Path(sys.argv[1]).read_text().replace("@CYW43439_FIRMWARE@", str(Path("../cyw43439.bin").resolve()))
Path(".config").write_text(config)
PY
make olddefconfig
make -j4
```

Save `nuttx.uf2` and `.config` separately for each version. The absolute firmware-asset path is the only substitution in the retained Pico config.

On a spare test board, enter BOOTSEL, save its full flash with `picotool save -a -v original.bin`, and verify with `picotool verify original.bin`. Store the backup privately. Use `picotool load -v nuttx.uf2` and `picotool reboot`. Select the correct device explicitly if multiple Picos are connected. After testing, enter BOOTSEL and restore with `picotool load -u -v original.bin`, verify the full backup, reboot and confirm the original firmware version.

Open the USB CDC NuttShell at 115200 baud with DTR asserted. Reopen the serial connection if the first connection after a reboot has no prompt. Run each command on both builds and check the output and `echo $?`. The matched physical run used this order: DHCP parser, video controls, PIO mapping/loopbacks, Wi-Fi workload, then the isolated DMA acknowledgement test. Run `hwcheck dma-ack` even when the stock mapping check fails.

| Draft | Reproduction and result |
| --- | --- |
| [#6 PIO DREQ](https://github.com/yongkyuns/nuttx/pull/6) | `hwcheck dma` checks every PIO/state-machine/direction mapping, then runs 60 loopbacks. Stock reports 8 mismatches and stops. Patched reports 0 mismatches and 60 completed loopbacks. |
| [#4 DMA acknowledgement](https://github.com/yongkyuns/nuttx/pull/4) | `hwcheck dma-ack` uses reference DREQ numbers to isolate interrupt acknowledgement. Stock stops at the first iteration with 0 completed loopbacks and 0 preserved pending cases. Patched reports 60 of each, zero failures. |
| [#8 V4L2 controls](https://github.com/yongkyuns/nuttx/pull/8) | `hwcheck video` exercises native ioctls with an emulated sensor lower half. Stock GET/SET fail with size 0 and EINVAL. Patched GET/SET use size 4, read back 42, and propagate the controlled EIO. |
| [Apps #1 DHCP PAD](https://github.com/yongkyuns/nuttx-apps/pull/1) | `hwcheck dhcp` executes ten valid Offer/ACK parser inputs. Stock reports 4 failures, patched reports 0. |

For [#3 CYW43439 receive counter](https://github.com/yongkyuns/nuttx/pull/3), run the isolated host regression first. Exercise the real radio on both builds using a private test network and a local Mac or PC on the same subnet. The following are NuttShell commands; substitute the lab SSID, password and local peer address. Do not save credential-bearing console output in test reports.

```
ifup wlan0
wapi scan wlan0
wapi scan wlan0
wapi scan wlan0
wapi psk wlan0 "<password>" WPA_ALG_CCMP WPA_VER_2
wapi essid wlan0 "<ssid>" WAPI_ESSID_ON
ifconfig wlan0 dhcp
ping -c 10 -s 16 <local-peer-ip>
ping -c 10 -s 64 <local-peer-ip>
ping -c 10 -s 256 <local-peer-ip>
ping -c 10 -s 512 <local-peer-ip>
```

Both firmware versions initialized, associated and obtained a DHCP lease. The matched run returned 40/40 stock and 38/40 patched pings. The physical radio workload is a compatibility check. The direct PIO sample-count measurement is documented below. Live router PAD traffic capture remains open.

### Direct RP2350 PIO sample count (#3)

Repeat the Pico stock/patched build using only the #3 patch for the patched case and the same Pico configuration. Instead of the shared test application, install the PIO count test and extract the exact driver setup and program from the selected source revision:

```sh
cp "$KIT/pio-count.c" apps/examples/hello/hello_main.c
python3 "$KIT/extract-pio.py" nuttx/arch/arm/src/rp23xx/rp23xx_cyw43439.c apps/examples/hello
```

Use the same private RP23xx include paths and Pico build steps above. On a Pico 2 W with GP2 unconnected, the test configures GP2 as an internally pulled-up input. It uses the actual native read-loop instructions, the extracted Y-register setup and the original 32-bit autopush mode on a physical PIO state machine. A test-only push after the loop emits the residual input shift register so the number of ones equals the number of samples. The test does not drive the radio pins.

Run `hwcheck` in NuttShell on each image. Expected:

```text
Stock:   PIO_COUNT_SUMMARY cases=36 exact=0 extra=36 invalid=0
Patched: PIO_COUNT_SUMMARY cases=36 exact=36 extra=0 invalid=0
```

The twelve transfer lengths from 1 to 2048 bytes are tested for all three bus functions, including the F1 delay. For a one-byte F0 read, the stock state machine samples 33 bits (tail 1), and the patched state machine samples exactly 32 (tail 0). This measures the executed PIO loop and actual silicon FIFO behavior with a controlled input. Live radio traffic is exercised separately.

### CoreS3 (ESP32-S3)

Use Xtensa ESP GCC 16.2.0 and normal NuttX build prerequisites. The tested config selects the upstream ESP32-S3 DevKit BLE configuration, USB Serial/JTAG NuttShell, 16 MiB flash and native RAM logging. Native NuttX preparation fetches its pinned Espressif HAL.

```sh
cd nuttx
tools/configure.sh -l -a ../apps esp32s3-devkit:ble KCONFIG_OLDDEFCONFIG=olddefconfig
cp "$KIT/cores3.config" .config
make olddefconfig
make -j4
```

Save `nuttx.bin` and `.config` for each version. Use a spare development board with secure boot and flash encryption disabled. Identify the board and use its actual USB Serial/JTAG port. Back up and verify the full 16 MiB before installing the direct-boot test image. For this unprotected development board, the esptool 4.9 commands used were `read_flash 0x0 0x1000000 original.bin`, `verify_flash 0x0 original.bin`, and `write_flash --flash_size keep --flash_mode keep --flash_freq keep 0x0 nuttx.bin`, with `--chip esp32s3 --port <port> --baud 921600`. Confirm flash size and protection state with the read-only `flash_id` and `get_security_info` commands. Use the same write command with `original.bin` to restore, then verify the full backup and confirm boot. Preserve the backup privately until restoration succeeds. No permanent hardware state needs to be changed.

At the NuttShell console, run the following on each image.

| Draft | Reproduction and result |
| --- | --- |
| [#5 Bluetooth UUID](https://github.com/yongkyuns/nuttx/pull/5) | `hwcheck uuid`: stock 65,536 failures, patched zero. |
| [#9 Xtensa wchar limits](https://github.com/yongkyuns/nuttx/pull/9) | `hwcheck wchar`: stock header minimum −65,536 vs compiler 0; patched header/ compiler both 0 and max 65,535. |

For [#7 ACL logging](https://github.com/yongkyuns/nuttx/pull/7), compile the native Mac BLE peer once, outside the NuttX console:

```sh
swiftc "$KIT/ble-peer.swift" -o ble-peer
```

On each newly booted board, run `hwcheck ble`, then `hwcheck logwarn`. Run `./ble-peer` on the Mac; it makes three connections and reads a fixed 20-byte value twenty times per connection. On the board, run `hwcheck ble-count` and `hwcheck logcount`. Then run `hwcheck loginfo`, repeat the peer command and read both counts again.

Expected output from the matched hardware run:

| Measurement | Stock | Patched |
| --- | ---: | ---: |
| Warning mask routine ACL messages | 63 | 0 |
| Warning / error markers | 1 / 1 | 1 / 1 |
| Routine ACL messages retained at info mask | ≥29 | ≥29 |
| Total successful reads after both phases | 120 | 120 |

The info-level log filled its 64 KiB buffer, so the retained message count is a lower bound. This test exercises real BLE traffic and verifies the selected log severity. The independent host source check covers preservation of the existing fault diagnostics.

### Physical CoreS3 GC0308 scalar controls (#8)

CoreS3 has a GC0308 camera with the reset on AW9523 P1_0 and I2C SDA/SCL on GPIO12/11. [Board pin map](https://docs.m5stack.com/en/core/CoreS3). The scalar-control test uses the actual NuttX GC0308 sensor driver and the real I2C peripheral, with idle data callbacks because no frame acquisition is requested. Reset only the camera's documented expander bit, preserving the other outputs. The physical sensor is identified by chip ID 0x9b. The fixture records the scalar size handed to the native sensor without altering its behavior, reads back the actual mirror register, and waits 50 ms after writes for the register to settle.

Use a clean source pair for each image. Stock uses no patches; the patched run applies only #5 and #8. Use `cores3-camera.config` instead of `cores3.config`. Install the shared app as above, with the added sensor test command and file:

```sh
cp "$KIT/hwcheck.c" apps/examples/hello/hello_main.c
cp "$KIT/camera-qualification.c" apps/examples/hello/camera-qualification.c
python3 - <<'PYSETUP'
from pathlib import Path
p = Path("apps/examples/hello/hello_main.c")
s = p.read_text().replace("int main(int argc, char **argv)", "extern int real_camera_test(void);\n\nint main(int argc, char **argv)")
s = s.replace("if (argc<2) return 1;", 'if (argc<2) return 1;\n  if (strcmp(argv[1],"camera")==0) return real_camera_test();')
p.write_text(s)
p = Path("apps/examples/hello/Makefile")
s = p.read_text().replace("include $(APPDIR)/Application.mk", """ifeq ($(CONFIG_VIDEO_GC0308),y)
CSRCS += camera-qualification.c
CFLAGS += -I$(TOPDIR)/arch/xtensa/src/esp32s3
endif

include $(APPDIR)/Application.mk""")
p.write_text(s)
PYSETUP
```

Build and safely flash the CoreS3 as described above. On each image run `hwcheck uuid` and `hwcheck camera`. The patched UUID code includes the final full-file indentation fix. Expected native test results:

| Measurement | Stock | Patched |
| --- | ---: | ---: |
| GC0308 ID | 0x9b | 0x9b |
| Scalar GET / SET / readback delegated size | 0 / 0 / 0 | 4 / 4 / 4 |
| Physical mirror register after setting HFLIP=1 | 1 | 1 |
| Readback | 1 | 1 |
| Unsupported brightness control | ENOTTY | ENOTTY |
| Restored physical mirror bit | 0 | 0 |
| Test exit status | 1 | 0 |

The native GC0308 driver accepts the scalar despite size 0 before the patch, so the direct physical test isolates the metadata defect rather than requiring a sensor failure. The earlier emulated lower half rejects the invalid size, demonstrating the resulting generic ioctl error. [Full matched control output](camera-control-results.txt).

## Repeat and report

Use fresh stock and patched trees or reset the disposable copies to their pinned revisions, and repeat the fixture installation and build for each version. Retain both effective configs, test output, image hashes, and toolchain version. Compare configs before drawing conclusions. Build timestamps can change the image hash between runs. Run the isolated host checks against the original source trees first, and verify the full original flash backup after the target session.

The original test runs are summarized in the eight fork drafts. These commands and files are a reproduction kit for review. Production code remains in the individual one-file patch branches.
