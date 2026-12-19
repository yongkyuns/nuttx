# Native CYW43439 receive and frame-pool test

This is the physical-radio follow-up for [NuttX draft #11](https://github.com/yongkyuns/nuttx/pull/11). It uses a Pico 2 W's own CYW43439, the real gSPI controller and driver, and a local Mac Wi-Fi peer. The firmware counts real receive calls and pool operations. The test does not substitute a transport or provide frames to the driver.

Use the [pinned Pico source, radio firmware, configuration, compiler and flash restoration steps](../../README.md#pico-2-w-rp2350). Start each build from the clean pinned source. Apply only `../patches/nuttx/bcmf-gspi-rx-ownership.patch` to the patched copy before installing instrumentation. The stock and patched files must match the hashes in [cases.json](../cases.json).

From the directory containing `nuttx/` and `apps/`, set `LIVE` to this directory in the validation kit.

```sh
cp "$LIVE/live-hwcheck.c" apps/examples/hello/hello_main.c
cp "$LIVE/review-probe.h" apps/examples/hello/
cp "$LIVE/review-probe.h" nuttx/drivers/wireless/ieee80211/bcm43xxx/
python3 "$LIVE/instrument-live.py" nuttx
```

The test-only counters are incremented in the existing receive and frame pool paths. Production branches contain no measurement code. The pool's allocation-minus-release count is sampled after work settles. The pinned config provides 32 pool entries and a 590-byte Ethernet packet limit.

Build, flash and boot each image in turn. The paced run used the same fixture with a fixed 10 ms delay; the burst version makes the delay an argument. Both used the same effective configuration and CYW43439 Wi-Fi firmware (SHA-256 `95fec95d0bdbe59ab0906cfc4f56d9dbea089fe5f8f668650d2d5c160ccc0c81`). Run `hwcheck stats`, then follow the [Wi-Fi scan, association and DHCP commands](../../README.md#pico-2-w-rp2350) with an owned lab network and local peer. Run `hwcheck stats` again after association. Use a separate terminal on the Mac to count the sequence and data of the device's ordinary UDP datagrams:

```sh
python3 "$LIVE/udp-peer.py" <mac-ip> <pico-ip> 43210 2000 512
```

On the board, run the corresponding workload. The last argument is the delay in microseconds between datagrams. Omit it for the default 10 ms delay. Stop the receiver when the board reports completion, and record its counts. Repeat with 64-byte and 512-byte datagrams. Observe the pool after each run.

```text
hwcheck send <mac-ip> 43210 2000 512 0
hwcheck stats
ping -c 5 -s 64 <mac-ip>
ping -c 5 -s 512 <mac-ip>
hwcheck stats
```

A local Mac-to-Pico ping workload also exercises normal incoming traffic. Restore and verify the original full flash backup after both builds. Keep the flash backup and network credentials private.

The earlier [controlled tests](../README.md#pico-2-w-hardware-test) use the actual driver compiled for RP2350 with deterministic gSPI input and check credit handling and pool ownership explicitly. This physical-radio test observes whether the controller naturally emits those updates under ordinary Wi-Fi traffic.


## Results

| Physical workload | Stock | #11 only |
|---|---:|---:|
| Paced UDP received (64 and 512 bytes) | 899/900 | 895/900 |
| Burst UDP received (64 and 512 bytes) | 3,988/4,000 | 3,993/4,000 |
| Pings, both directions across the two runs | 80/80 | 80/80 |
| Receive-handler calls from actual controller status, paced + burst | 215 + 532 | 215 + 521 |
| Standalone credit-only header updates | 0 | 0 |
| Idle outstanding frames, after association and each workload | 1 | 1 |
| RX pool allocation failures | 0 | 0 |
| Burst TX pool allocation misses | 13 | 16 |

Both images scanned, associated, obtained DHCP leases, exchanged traffic and returned to their initial associated pool occupancy. All captured UDP datagrams passed the length and payload check. The 1,200-byte paced workload was outside the configured 590-byte Ethernet packet limit and failed identically on both builds; it is excluded from the valid-traffic totals. The burst tests use only sizes that fit the configuration.

The real controller did not send any standalone credit-only frames or report a malformed receive header during these workloads. The live run establishes hardware compatibility and an unchanged pool baseline. A naturally occurring control-only update remains unobserved. The prior controlled RP2350 test exercises the corrected branches directly.

[Build hashes and recorded physical output](live-results.txt).
