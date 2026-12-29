# badgemagic-firmware

Hardware details and information to build an open firmware for Bluetooth LED badges, compatible with [Badge Magic app](https://github.com/fossasia/badgemagic-android)

## Prerequisites

First you need to set the `MRS_TOOLCHAIN_URL` in the `.env` file.

```sh
cp .env.template .env
```

- Visit https://file.mounriver.com/download
- Select "Linux"
- Click on "Toolchain&Debugger" > "MRS_Toolchain_Linux_x64_V230.tar.xz"
- In your browser download, click "Copy download URL" and paste it into your .env file as `MRS_TOOLCHAIN_URL`

## Modifications of this fork

- Add a Docker-based workflow and `flash.sh` script to ease building and flashing the firmware

    ```sh
    bash flash.sh
    ```

- Default to `DEBUG=1` and `LED_T_PB6=1`, see [Board variants](#board-variants)

- Simplify the bluetooth protocol and allow sending streaming full framebuffers over BLE while the device is on

- Run animations on the badge itself as WebAssembly programs, see [WebAssembly animations](#webassembly-animations)
- Require Bluetooth pairing before frames are accepted, see [Pairing](#pairing)
- Install firmware over Bluetooth, see [Updating over Bluetooth](#updating-over-bluetooth)

## Pairing

The badge only accepts frames over an encrypted link from a device that has paired with it.

To pair a new device, hold KEY2 until the display shows `PAIR`, then release it. `PAIR` stays on the display for as long as new devices can pair, which is one minute; press KEY2 again to end it earlier. When the device connects, the badge shows a six-digit code: type it into the pairing dialog of the phone or computer. The display then shows `PAIRED`. The pairing is stored on both sides, so later connections need neither the button nor a code.

While `PAIR` is shown, devices that are paired already are disconnected, so they do not keep the new one out. Outside that time new devices cannot pair. A device that connects without pairing is disconnected after 30 seconds. The stock Badge Magic app does not pair and no longer works with this firmware.

To forget all paired devices, hold KEY2 until the display shows `PAIR`, release it, and then hold KEY1 until the display shows `UNPAIR`. Also remove the badge from the Bluetooth settings of the phone or computer before pairing again.

## Installation

> **Warning:** Flashing a badge this firmware does not support can brick it. Many LED badges look the same from outside. Open the badge and check that the chip is marked **CH582M** and that the display has **44** columns.

There are no prebuilt binaries of this fork: [build](#build) the image for your [board variant](#board-variants) first. Install [wchisp](https://github.com/ch32-rs/wchisp?tab=readme-ov-file#installing).

### First installation

The manufacturer's firmware cannot be updated from the outside, so the first installation goes through the bootloader of the chip. The bootloader only starts when the chip goes through a power-on reset while KEY2 is held. KEY2 is the button on pin PB22, on most boards the one near the USB port. A badge with its battery connected never loses power, so there are two ways in:

- Disconnect the battery, then hold KEY2 while plugging in the USB cable.
- Or plug in the USB cable, hold KEY2, and short capacitor C3 for a moment with metal tweezers. Its place differs between boards, and a slip can damage the badge: see the [photos in the upstream firmware](https://github.com/fossasia/badgemagic-firmware#installation).

A single lit LED near the middle of the display shows that the bootloader runs. It only waits for about ten seconds, so start the installation first and enter the bootloader while it waits:

```sh
./install.sh build/badgemagic-ch582.bin
```

The script stops if the chip is not a CH582. Otherwise it saves the data flash of the badge to a file, resets the chip configuration, erases the data flash and writes the firmware. The data flash is erased because the manufacturer's firmware keeps data of its own where this firmware stores its pairings.

To be able to go back to the manufacturer's firmware, read it out **before** the first installation, as described for the [upstream firmware](https://github.com/fossasia/badgemagic-firmware#restoring-the-original-firmware). It cannot be read afterwards.

Then reconnect the battery and [pair](#pairing) a computer. Later versions are installed over Bluetooth.

These steps follow the procedure of the upstream firmware. With this fork they have not yet been run on a badge in its factory state.

### Board variants

The boards differ in how the display and the buttons are wired. The variant is chosen when building:

| Board | Build command |
|-------|---------------|
| Second generation (USB-C), LED pin T on PB6 | `make` |
| Second generation (USB-C), LED pin T on PB23 | `LED_T_PB6=0 make` |
| Third generation (USB-C) | `HARDWARE_REV3=1 make` |
| First generation (Micro-USB) | `HARDWARE_REV1=1 LED_T_PB6=0 make` |

Add `KEY1_ACTIVE_LOW=1` for a board whose KEY1 connects pin PA1 to GND instead of to VCC. Switching variants needs `make clean` first.

Only the first row has run on a badge with this fork. The other pin assignments are taken from the [upstream firmware](https://github.com/fossasia/badgemagic-firmware#building-and-flashing-per-hardware-variant), which also helps to identify a board.

A wrong variant does no harm and shows as follows. As long as the six digits of the pairing code can still be read, the right variant can be installed over Bluetooth.

| Symptom | Change |
|---------|--------|
| Display columns 39 and 40 stay dark | the other value of `LED_T_PB6` |
| Several columns and scattered LEDs stay dark | `HARDWARE_REV3` |
| KEY1 does nothing | `KEY1_ACTIVE_LOW=1` |


### Updating over Bluetooth

Once this firmware is on the badge, later versions can be installed from a paired computer without opening the bootloader:

```
pip install bleak
./ble-update.py build/badgemagic-ch582.bin
```

The badge collects the image in the unused upper half of its flash, and only replaces the running firmware when the checksum matches. A transfer takes about two minutes and resumes after a dropped connection. Paired devices are kept.

Every paired device can install firmware this way. The update goes through the firmware itself: an image without it, or one whose Bluetooth does not work, has to be replaced through the bootloader. The same applies if power is lost in the few seconds in which the new image is copied into place. Images are limited to 224 KiB.

To enter the bootloader from this firmware, keep holding KEY2. After half a second pairing opens (or closes, if it was open), after about three seconds the display shows `BOOT`, and after about five seconds the badge resets into the bootloader: keep KEY2 held until the single LED lights up. Releasing KEY2 while `BOOT` is shown goes back. This has only been built, not yet confirmed on a badge. If it does not work, or the firmware no longer runs, enter the bootloader as for the first installation.

To replace a firmware through the bootloader, enter it and run `wchisp flash build/badgemagic-ch582.bin`. This keeps the pairings; `install.sh` would erase them.

To show something on the badge, run the [badge-dashboard](https://github.com/Legion2/badge-dashboard) app.

## Usage

For usual usages, please refer to [badgemagic-android](https://github.com/fossasia/badgemagic-android) and [led-name-badge-ls32](https://github.com/fossasia/led-name-badge-ls32).

### Transferring Bitmap

#### over BLE

See [BadgeBLE.md](BadgeBLE.md).

#### over USB HID

From the device perspective, the data format is just the same as [the BLE Data
Format](BadgeBLE.md#data-format). The only difference is the data width. It's 64 bytes, while BLE, is only 16.

Located at Interface 0x00 and Endpoint 0x01. Interface Number and Enpoint Address might not be always fixed, any app using this should check them before using. 

For more detail about USB HID, please refer to [USB HID Device Class
Definition](https://www.usb.org/hid).

#### over USB CDC ACM

Similar to USB HID, but more convenient. From the host's perspective, it appears as a serial device, which can be interacted directly without the additional library. e.g. A `bitmap.bin` file with a format just like [the BLE Data Format](BadgeBLE.md#data-format) can be transferred to the badge by:

```sh
stty -F /dev/ttyACM0 raw && cat bitmap.bin > /dev/ttyACM0
```

For more detail about USB CDC ACM, see [Class definitions for Communication Devices 1.2](https://www.usb.org/document-library/class-definitions-communication-devices-12).

### Read firmware version from the badge

#### over BLE

This firmware was implemented following [the BLE Device
Information](https://www.bluetooth.com/specifications/specs/device-information-service-1-1/)
standard. Any device with BLE-capable can easily get the version by reading the
value of the Firmware Revision String Characteristic (0x2A26) in the Device
Information Profile (0x18A).

#### over USB

The version can be read from USB by reading the [USB Serial Number
String](https://www.usb.org/document-library/usb-20-specification).

#### from the screen

While the badge is in charging state, it display a animation followed by a
version repeatedly.

![Badge Magic LED charging animation](assets/charging-animation.gif)

## Development

### Tools

- [GNU make](https://www.gnu.org/software/make/)
- A RISC-V GCC: the [xPack GNU RISC-V Embedded GCC](https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases) (13.4.0-1 is the version this fork is built with, on macOS and Linux), or the [MounRiver Toolchain](http://file-oss.mounriver.com/tools/MRS_Toolchain_Linux_x64_V1.91.tar.xz)
- [wchisp](https://github.com/ch32-rs/wchisp)
- Python 3 with [bleak](https://pypi.org/project/bleak/), for updating over Bluetooth

### Build

Set the toolchain location to the path of its tools up to and including the prefix of their names, e.g.:

```sh
export PREFIX=../xpack-riscv-none-elf-gcc-13.4.0-1/bin/riscv-none-elf-
```

Simply run `make` to build the firmware, with the output directed to the `build/` directory. See [Board variants](#board-variants) for the other boards. To specify a custom output directory:

```sh
BUILD_DIR=custom-dir make
```

> [!NOTE]
>
> Switching the board variant will require a clean build to make sure the new
> build does not contain the previous build blob. To rebuild:
>
> ```sh
> make clean all
> ```

To flash the firmware, enter the bootloader, then run:

```sh
BUILD_DIR=custom-dir-if-needed make isp
```

### Debugging

#### Logging over UART

Currently, only the UART1 with baudrate=921600 is used for debuging. To
enable the log from UART, set the DEUBG=1 when build the project.

Any USB to UART dongle will work. Use your favorite terminal emulator to see the
log, e.g.:

```sh
picocom -b921600 /dev/ttyUSB0 --imap lfcrlf
```

The [badgemagic-hardware](https://github.com/fossasia/badgemagic-hardware) have
this UART wired over USB-C. So it can be used without opening the case, but
required an [aditional hardware](https://oshwhub.com/mangogeek/typec) to split
the serial lines from USB-C.

#### Logging over USB CDC-ACM

This is convenient as it doesn't require additional hardware, but it may not be
useful for early logging when the USB is not yet initialized, and the user cannot open
the serial port quickly enough.

Use `cdc_tx_poll()` to log to this serial channel.

#### On-chip Debugging

This is a mystery.

### Add a new BLE Profile

To create a new custom data exchange channel, add a new BLE profile to the firmware
by duplicating `/src/ble/profile/legacy.c` and reconfig it. Rename
`xxx_registerService()` function. Call this function after `peripheral_init()` to
register your new profile.

For more detail of how to config a gatt service, see [BLE GATT](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/host/generic-attribute-profile--gatt-.html).

### Add a new USB Composite Device

To add a new custom USB Composite Device (e.g., keyboard, mouse, speaker, etc.), duplicate `src/usb/composite/hiddev.c`. Rename and configure the file according to the Device Class you intend to implement, then call your device's `xxx_init()` function in `usb_start()` to initialize it. Each device class has specific specifications, so be sure to refer to them when implementing your new device.

## Hardware Information

BadgeMagic target hardware features a custom 11x44 LED matrix display, 
Bluetooth LE and low power consumption.

### Chipset

The design relies on a single MCU. 
MCU type has changed depending on manufacturer batches.

* ARM M0 variant based on [MM32L062PF](http://www.mindmotion.com.cn/en/download.aspx?cid=2564)
* ARM M0 variant based on [MM32W062](http://www.mindmotion.com.cn/en/download.aspx?cid=2564)
* RISC-V variant based on [CH582M](https://www.wch.cn/products/CH583.html)

See specific pages regarding each version of the hardware below

### Display

The custom 11x44 LED dot matrix displays using persistence of vision.

Bitmaps are drawn using 24 pins in [charlieplexing](https://en.wikipedia.org/wiki/Charlieplexing) technique.

<img src="/assets/CharlieplexedArray4.png" alt="charlieplexing Original at https://en.wikipedia.org/wiki/Charlieplexing#/media/File:CharlieplexedArray4.png" style="height: width:700px;"/>

## Firmware

Manufacturer firmware is closed source. Creating an open source compatible firmware is the goal of this project.

### Functionalities

The badge stores bitmaps with preconfigured animation sequences.
It uses 8 memory banks that can be used alternatively.

The 2 buttons configuration:

* Top button
    * Switches device on or off (long press)
    * Changes to Bluetooth upload mode (short press when on)
* Bottom button
    * Switches to badge display instead of charging screen when plugged with USB
    * Switches memory bank when displayed
    * Changes brightness level (long press)

### Upload Protocol

Here is some documentation on the [BLE package format](BadgeBLE.md). There still are some unclear parts, but it seems to work.

See original [led-name-badge-ls32](https://github.com/fossasia/led-name-badge-ls32) for USB update protocol reverse engineering

See [Badge Magic app](https://github.com/fossasia/badgemagic-android) for Bluetooth update protocol

#### Bluetooth Stack

```
Address 38:3B:26:CC:03:C1
Name LSLED
Class 0x0
Appearance 0x0
Device UUID 0000fee0-0000-1000-8000-00805f9b34fb
or 0000fee1-0000-1000-8000-00805f9b34fb
```

## WebAssembly animations

The badge runs an animation as a small WebAssembly module, up to 20 times a second, without a Bluetooth connection. A program whose frame takes longer than 25 ms runs slower: the badge pauses after each frame for as long as the frame took, so Bluetooth keeps working. The interpreter is [wasm3](https://github.com/wasm3/wasm3), a git submodule in `lib/wasm3`: run `git submodule update --init` after cloning. Some programs are compiled into the firmware image (`src/wasm/programs/`), and one more can be [sent over Bluetooth](#sending-a-program-over-bluetooth); KEY2 switches to the next one. While frames are streamed over Bluetooth the stream has the display, and the program continues two seconds after the last streamed frame.

### What a program looks like

A module exports `frame` and may import three functions from the module `badge`:

| | Signature | Meaning |
|---|---|---|
| export | `frame(t: i32)` | Draw one frame. `t` is the time in milliseconds since the program started. The frame starts with all LEDs off. |
| import | `badge.set(x: i32, y: i32, on: i32)` | Switch the LED in column `x` (0 to 43, left to right) and row `y` (0 to 10, top to bottom) on or off. Positions outside the display are ignored. |
| import | `badge.get(x: i32, y: i32) -> i32` | 1 if that LED was on in the previous frame, else 0. Outside the display: 0. |
| import | `badge.rand() -> i32` | 32 random bits. |

State lives in globals, in the previous frame (`badge.get`), or in a small linear memory. `ripple.wat`, `life.wat` and `rain.wat` show one of each.

What the firmware accepts:

- Integer-only core WebAssembly 1.0. No floating point and none of the later proposals, except a memory with a custom page size.
- At most 1 KB of linear memory. A normal 64 KB page is twice the RAM of the chip, so a memory has to be declared with a page size of 1 byte: `(memory 44 44 (pagesize 1))`.
- The module, compiled by the interpreter, has to fit into its 3 KB of RAM (`ARENA_BYTES`). That is enough for 0.3 KB (mostly calls) to 0.6 KB (mostly arithmetic) of WebAssembly.
- Blocks nest at most 11 deep, and a function has at most 64 stack slots for its parameters, locals and operands.

### When a program misbehaves

Programs are treated as untrusted. A module is validated when it is loaded, every frame has a fuel budget, and calls can only nest until a fixed amount of stack is used. The display scan runs from a timer interrupt and never depends on the program. A program that fails is unloaded and the display shows a status and the duration of the slowest frame in milliseconds, for example `3 97.5`:

| Status | Meaning |
|---|---|
| 1 | Rejected: malformed, invalid, too big, or not using the interface above |
| 2 | Trapped: division by zero, `unreachable`, access outside its memory, calls nested too deep |
| 3 | Out of fuel: a frame did not finish within its budget |

### Sending a program over Bluetooth

A paired device can replace one program without installing firmware. The program is kept in the data flash, so it survives a power cycle, and KEY2 reaches it after the built-in ones. It is treated like every other program: validated when loaded, limited in fuel, memory and stack.

The packets go to the characteristic `0xFEE1` that also takes frames and firmware, are 17 bytes long and need the authenticated link. Numbers are little endian.

| First byte | Rest | Meaning |
|---|---|---|
| `0xD0` | size (4 bytes), CRC-32 (4 bytes) | Begin: removes the stored program and expects `size` bytes, 1 to 2048. Refused with an error for another size. |
| `0xE0 + n` | 16 bytes | The next chunk, `n` being its number modulo 32. The last one is padded. A chunk that is not the next one is skipped, so after a loss nothing is stored out of place. |
| `0xD1` | | Erase: removes the stored program. |

With the last chunk the badge compares the CRC-32 (the one of zlib) of what is in the flash with the announced one. Only then does it mark the program as present and start it right away, so the sender can learn what became of it. Streamed frames take the display back as usual: a sender pauses its stream until it has read the result. Firmware without this feature answers `0xD0` with an error and ignores the chunks.

The result is read, not notified: the Software Revision String (`0x2A28`) of the Device Information service holds 15 characters, for example `P130170A1B2C3D4`. A firmware that answers anything not starting with `P1` cannot receive programs.

| Characters | Meaning |
|---|---|
| `P1` | Version of this report |
| 1 digit | `0` no program, `1` upload under way, `2` stored but not run yet, `3` running, `4` rejected, `5` trapped, `6` out of fuel (the three statuses below), `7` the upload failed its checksum or the flash |
| 4 hex digits | Bytes of the current upload that arrived, in whole chunks. A sender continues from there after a loss. |
| 8 hex digits | CRC-32 of the program that is stored or being received |

A stored program stays at `2` while something else has the display: a stream, the charging screen, or pairing.

Where it is stored, and what that costs:

- Data flash offsets `0x7000` to `0x78FF`: one page for size, checksum and a marker, eight for the program. The bitmaps of the original firmware start at offset 0 and would reach this area with more than 28 KB of them; the Bluetooth bonds are at `0x7E00`. The upper half of the code flash is not available, the updater needs it.
- Chunks are written as they arrive, so the upload needs no buffer in RAM. Every upload erases and writes up to nine pages.
- The program runs from the flash in place and is limited by the 3 KB of RAM of the interpreter long before it reaches 2048 bytes.
- A program that crashes the badge on every start would keep it from being replaced, as a crash restarts the badge. A new program therefore only starts by itself after a restart once it has drawn 600 frames (30 seconds) without failing. Until then the badge starts with the first built-in program, and KEY2 or a new upload starts the stored one.

`test/program` tests the receiving side on the host with damaged, truncated, oversized and random packets: `make -C test/program`.

### Working on it

`src/wasm/programs/generate.sh` assembles the `.wat` files into `src/wasm/programs.c`; it needs `wat2wasm` from [wabt](https://github.com/WebAssembly/wabt).

`make WASM_DEMO=1` builds a firmware that walks through all built-in programs, the misbehaving ones included. After each one it shows the status line above, then `F` and the bytes of RAM that were never used so far.

The tests in `test/wasm` run the same code on the host and, to measure instructions, memory and stack, as RV32 code under QEMU:

```
make -C test/wasm
make -C test/wasm rv32 PREFIX=<path to riscv gcc>/riscv-none-elf- QEMU=<path to>/qemu-system-riscv32
```

## Variant Specific Instructions

Currently, only the RISC-V version is targeted as it seems the only one produced at the moment.

### RISC-V CH582 Instructions 

Please go to [CH582 Badge Instructions and Reverse Engineering](CH582.md)


