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

All eight tests should report OK. To run one, append `--case <slug>` from [cases.json](cases.json). For #3 in particular, use `--case rp23xx-pio-rx-count`: the host instruction model checks 36 receive-length cases. The original PIO program samples one extra bit and the corrected setup matches the expected count. Ordinary physical Wi-Fi traffic alone did not reproduce a packet-delivery improvement.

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

Both firmware versions initialized, associated and obtained a DHCP lease. The matched run returned 40/40 stock and 38/40 patched pings. The host model establishes the counter correction; the physical radio workload is a compatibility check. Direct physical PIO bit-count measurement, router PAD capture and a physical camera lower-half test remain open.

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

## Repeat and report

Use fresh stock and patched trees or reset the disposable copies to their pinned revisions, and repeat the fixture installation and build for each version. Retain both effective configs, test output, image hashes, and toolchain version. Compare configs before drawing conclusions. Build timestamps can change the image hash between runs. Run the isolated host checks against the original source trees first, and verify the full original flash backup after the target session.

The original test runs are summarized in the eight fork drafts. These commands and files are a reproduction kit for review. Production code remains in the individual one-file patch branches.
