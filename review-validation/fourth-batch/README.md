# Fourth batch: radio IRQ state, video open rollback and simulator UART PTYs

Three independent small NuttX corrections. Two target the real Pico 2 W runtime; the third targets the native macOS simulator and its real host pseudo-terminal. [cases.json](cases.json) records exact receiving source and production file hashes. The fork-only CI base contains the checkout and lint baseline corrections from the previous batch, outside each production PR diff.

## Sources and toolchains

Check out NuttX `ea17c68998b07d616f6c62e484ae239403220265` and Apps `88cbf7b8225c5a711d5b06995b4493555fcc1253` in a disposable directory, side by side. Use the first kit's [source, compiler, radio firmware and Pico configuration instructions](../README.md#pico-2-w-rp2350). This campaign uses macOS 27.0.1 ARM64, Arm GNU GCC 16.2.0 and Apple Clang 21.0.0. Set `WAVE` to this directory and `KIT` to its parent.

## Physical Pico 2 W

Starting from clean pinned sources, build the stock image with only the following test fixture. For the candidate, first apply the two production patches.

```sh
git -C nuttx apply "$WAVE/patches/nuttx/rp23xx-cyw-irq-state.patch"
git -C nuttx apply "$WAVE/patches/nuttx/video-open-rollback.patch"
```

Use the same fixture on both source trees:

```sh
cp "$WAVE/hwcheck.c" apps/examples/hello/hello_main.c
python3 "$WAVE/instrument-irq.py" nuttx
```

Build with the first kit's pinned `raspberrypi-pico-2-w:telnet` configuration adapted to USB CDC, including its video upper-half and `hwcheck` application settings. The effective configurations are identical. Follow the first kit's full flash backup, load, restore and verification steps.

In NuttShell, run:

```text
hwcheck irq
echo $?
hwcheck video
echo $?
```

The IRQ test invokes the actual RP2350 gSPI interrupt functions in a controlled order before the radio is powered up. It registers a temporary edge handler on the real CYW43439 data/IRQ pin, reads the RP2350 enable register after each operation, balances the stock counter, disables and detaches the temporary handler, then lets the normal driver initialize. The two sequences check repeated enable followed by a daemon disable during a transfer, and an enable request while a transfer is masked. A `1` means the physical pin's IRQ enable bits are set. The expected sequences are independent of the implementation.

The video test opens a native registered V4L2 capture device on the microcontroller with deterministic emulated sensor and data lower halves. It verifies a sensor failure does not initialize the data path, then makes data initialization fail after the sensor has succeeded. It checks rollback, the next open, two simultaneous descriptors, and last close. The test-only lower halves intentionally track active state and reject duplicate initialization.

Run the first kit's private Wi-Fi association steps. Ping the local Mac from the Pico 10 times each at 16 and 512 payload bytes, ping the Pico from the Mac 20 times, scan again, then ping the Mac five more times at 64 bytes. Record the counters without retaining addresses or credentials. Restore and verify the original device flash.

| Physical measurement | Stock | Patched |
|---|---|---|
| IRQ repeated-enable/disable sequence | 11001100 | 11000100 (expected) |
| IRQ enable-during-transfer sequence | 101100 | 100100 (expected) |
| Video data-init failure | Sensor uninit 0; active 1 | Sensor uninit 1; active 0 |
| Video open retry | ENODEV | Opens |
| Two-open and final-close control | Pass after fixture cleanup | Pass |
| Ordinary Wi-Fi pings, both directions | 35/45 | 44/45 |

Both images completed association, DHCP, scans and post-scan pings. Initial small-packet ping loss varied; the test establishes normal radio operation and deterministic hardware IRQ mask transitions, without establishing a causal throughput or dropout improvement. The controlled sequence runs the actual IRQ register operations but does not induce simultaneous ISR and multicore transfers. The video regression exercises the real upper half on a physical target with emulated lower halves.

## Native macOS simulator

Use a fresh pinned source tree and the native arm64 macOS compiler. For the fully patched build apply:

```sh
git -C nuttx apply "$WAVE/patches/nuttx/sim-macos-pty.patch"
```

For a third, configuration-only control, apply only the Kconfig part of the patch (the exact patch can be applied with `--include=arch/sim/Kconfig`). The stock source is unmodified. Install the same guest fixture in each Apps checkout:

```sh
cp "$WAVE/sim-hwcheck.c" apps/examples/hello/hello_main.c
cd nuttx
tools/configure.sh -m -a ../apps sim:nsh KCONFIG_OLDDEFCONFIG=olddefconfig
python3 "$WAVE/configure-sim.py"
make olddefconfig KCONFIG_OLDDEFCONFIG=olddefconfig
make -j4
```

On Apple Silicon, the fixture uses C only and disables unused C++ initialization and coverage. The initial C++ initialization selection caused an unrelated assembly-header build error in upstream; disabling it in all matched test configurations allowed the native simulator to build without another source change.

The stock effective configuration drops the requested SIM_UART_PTY option on macOS. Both candidates retain it. The only effective configuration difference between stock and the fully patched image is SIM_UART_PTY=y. The test program uses a reserved, nonexistent host path as its UART name; the patched SIM_UART_PTY mode allocates a private host PTY instead. Save each native image under a different name and run:

```sh
python3 "$WAVE/run-sim-pty.py" ./nuttx-stock
python3 "$WAVE/run-sim-pty.py" ./nuttx-config-only --expect-buffered
python3 "$WAVE/run-sim-pty.py" ./nuttx-patched --patched
```

The process is launched with redirected stdout. The patched peer waits for the published PTY path, opens that actual host device, exchanges four known bytes in each direction and checks the exact reply. The configuration-only case proves that exposing the option does not by itself make the buffered PTY announcement available. All simulator processes and PTY handles are closed when each test finishes.

| Native Mac case | Result |
|---|---|
| Stock | SIM_UART_PTY disabled, UART open ENOENT |
| Kconfig only | PTY announcement buffered; no peer exchange |
| Full patch | Three native simulator runs, path visible and exact 4-byte traffic in both directions |

The host PTY implementation is already portable upstream. The proposal admits macOS in the configuration and makes the endpoint announcement immediate; the actual host operation remains the existing native implementation.

## Review

All modified C/header source files passed full-file nxstyle; every changed file passed upstream codespell rules and UTF-8 conversion checks. The IRQ draft corrects the two pre-existing formatting violations also handled in the errno draft; neither fix depends on the other. The video draft isolates failed-open rollback from the separate downstream close-error propagation change.

The stock and candidate build hashes, configuration hashes and actual runtime output are in [results.txt](results.txt). The two physical firmware images differ only by their two independent production corrections and the variant-specific test instrumentation binding. The simulator stock, configuration-only and full candidate images have the same C test fixture. Test instrumentation is confined to this kit.
