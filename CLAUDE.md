# badgemagic-firmware

Firmware for the 11×44 LED name badge with a WCH CH582M (RISC-V, Bluetooth LE). A fork of
https://github.com/fossasia/badgemagic-firmware that turns the badge into a display: the
[badge-dashboard](https://github.com/Legion2/badge-dashboard) app streams frames to it over an
encrypted Bluetooth link. `README.md` describes installation, pairing and updating for users.

## Build and verify

```sh
export PREFIX=<xpack-riscv-none-elf-gcc-13.4.0-1>/bin/riscv-none-elf-
make -j8                      # build/badgemagic-ch582.bin
```

- Run `make clean` after changing a build flag: objects of the other variant are reused otherwise.
- There are no tests, and the workflows in `.github` do not run in this repository. A change is
  proven by building it and running it on a badge. Say so plainly when a change was only built.
- Installing on a badge: `./ble-update.py build/badgemagic-ch582.bin` from a paired computer, about
  two minutes. `--check` reports whether the badge runs the image. With several badges in range
  pass `--address`.
- The badge takes one Bluetooth connection. Stop the app and other tools before connecting.

## Do not lock the badge out

The bootloader needs a person: KEY2 held during a power cycle, with the battery disconnected on an
unmodified badge. No way to enter it without a person at the badge is known. Every image that
goes onto a badge therefore has to keep the Bluetooth update working:

- Keep `src/update.c` and the hook that calls it in `src/ble/profile/legacy.c`.
- The image must stay below 224 KiB (`0x38000`). The upper half of the code flash is the staging
  area of the updater, so nothing else may be placed there.
- The image must boot, advertise and accept the existing pairings. A crash at startup can only be
  repaired through the bootloader.
- On `master` the charging screen runs before Bluetooth starts and ends on a KEY1 press or when
  charging stops. A badge that restarts while charging is unreachable until then.

## Rules the hardware imposes

- **The radio interrupt must preempt every other interrupt.** `main()` lowers the priority of the
  display, button and USB interrupts for this. A late radio interrupt breaks the integrity check of
  the encrypted link and drops the connection. Give a new interrupt the same low priority.
- **Keep Bluetooth write handlers and TMOS tasks short**, a few milliseconds. A task that ran for
  95 ms dropped the encrypted link within a second. Split long work across task runs.
- **Code that runs while flash is erased or written must sit in RAM** (`__HIGH_CODE`) and may only
  call RAM routines. This applies to the display scan interrupt and to `replace_firmware`.
- **The display scan runs in the TMR0 interrupt** and reads `fb`, one 16-bit word per column.
  Write complete frames to `fb`, so a half-drawn one never shows.
- **Writes are only accepted on an authenticated link.** New devices pair only for a minute after
  a long press on KEY2. Pairings live in the data flash at offset `0x7E00`: keep other data away
  from that page.
- **Buttons:** KEY1 is PA1 (power, brightness), KEY2 is PB22 (pairing). PB22 is also the boot pin
  of the chip.

## Working in the code

- Several sources have CRLF line endings (`src/main.c`, `src/update.c`, most of `src/ble/`), the
  rest LF. Keep the endings of each file; do not convert them.
- The bitmap list, the animations and the USB upload are leftovers of the upstream firmware. The
  badge never displays stored bitmaps. Do not build on them.
- `DEBUG=1` is the default and logs to UART1.
- Upstream has moved on since this fork branched in October 2024. Port fixes one by one and check
  that the code they touch exists here; do not merge upstream wholesale.
- Board wiring differs between badges, and a test badge may have been modified. Do not conclude
  from one badge that an installation or update step works on a badge in factory state.

## Pull requests

Branches and pull requests go to https://github.com/iceychris/badgemagic-firmware, base `master`.
State in the description what was run on a badge and what was only built.
