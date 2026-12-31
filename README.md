# MERIDIAN — Wi-Fi controller for the Yaesu G-450ADC

![firmware](https://img.shields.io/badge/firmware-v1.6.5-f0a63c) ![license](https://img.shields.io/badge/license-MIT-3ecf8e)

Turn your antenna from any phone, tablet or computer on your home network. MERIDIAN is a small relay board that sits near your tower, drives the rotator's motor, reads its position and serves its own web page. There's no app to install and no cloud service, and you don't need a rotator cable between the tower and the shack.

![The MERIDIAN dashboard, with a compass dial, jog buttons and presets](docs/images/dashboard-control.png)

*The dashboard in demo mode.*

## Will it work with my rotator?

| Rotator | Status |
|---|---|
| **Yaesu G-450ADC with a DC motor** (four wires) | **Supported.** This is the one it was built for and is used with. |
| Yaesu G-450A, G-450C, G-650A | Untested. These have AC motors and need different wiring. |
| Hy-Gain CD-45II, AR-40 | Untested. |
| Hy-Gain Ham-IV, T2X | **Not supported. Don't connect one.** Its position sensor shares a wire with the AC motor, and its brake needs separate control. |

Check the label and manual for your unit, because the AC and DC versions of the G-450 look alike. [Other rotators](docs/WIRING.md#other-rotators) has the details.

## Start here

1. **[Try the demo](#try-the-demo).** You don't need any hardware.
2. **[Follow the build guide](docs/BUILD-GUIDE.md).** It covers parts, firmware, wiring, checks and calibration, in order.
3. **[Read the user guide](docs/USER-GUIDE.md)** for everyday use, updates and backups.

| Also useful | |
|---|---|
| [Wiring reference](docs/WIRING.md) | Diagrams, terminal tables and how each circuit works |
| [Troubleshooting](docs/TROUBLESHOOTING.md) | Fault messages, Wi-Fi problems, a forgotten PIN |
| [Translator guide](translator/README.md) | Optional: keep using the buttons on your Yaesu control box |
| [API](docs/API.md) | Connect logging software or scripts |
| [Changelog](CHANGELOG.md) | What changed in each version |

## Before you build

> **This controller moves heavy equipment overhead, and it can do so while you're in another room.** Keep people clear of the antenna. Before anyone climbs, turn off the 24 V supply and pull the fuse. A software lock isn't enough.

- **Set a PIN.** There isn't one by default. Without it, anyone on your network can turn the antenna, replace the firmware, or download a backup that contains your Wi-Fi password.
- **Keep it off the internet.** The connection isn't encrypted. Use a VPN to reach it from away.
- **Keep backup files private.** They hold your Wi-Fi password and PIN in plain text.

You build and use this at your own risk. The [licence](LICENSE) gives no warranty.

## What you need

- [Waveshare ESP32-S3-Relay-6CH](https://www.waveshare.com/wiki/ESP32-S3-Relay-6CH) relay board
- 24 V DC supply and a 3–5 A fuse
- 470 Ω and 1 kΩ resistors, and a 100 nF capacitor
- Four-conductor rotator cable
- A multimeter and basic soldering tools

The [full parts list](docs/BUILD-GUIDE.md#3-gather-the-parts) explains what to look for in each one.

## Features

- **Compass dial.** Click a heading, type one, or hold a button to turn.
- **Full 450° travel.** It takes the shorter way round and shows the overlap.
- **Presets.** Up to 12 named headings, shared by every device.
- **Bearing calculator.** Enter a grid square for short-path and long-path headings.
- **Antenna switching.** Four spare relays run a 4-port switch, a 2-port switch with two accessories, or an A/B selector with three accessories.
- **Protection.** Stops on a stall, an over-long move, or a lost connection while you're holding a jog button. Motor Lock blocks all movement.
- **Wireless updates,** settings backup, live diagnostics and an event log.
- **Works like an app** when you add it to your phone's home screen.

## How it works

```text
 Phone or computer  )))  Wi-Fi  (((  MERIDIAN  ───── 4 wires ─────  Rotator
    in the shack                    in the garage                  on the tower
```

Two relays form an H-bridge that runs the DC motor in either direction. The rotator's position sensor connects to the board through two resistors, and the firmware converts its voltage into a heading.

![Connection diagram](docs/images/connection-diagram.svg)

**Want to keep your Yaesu control box?** An optional second board, the [translator](translator/README.md), reads its LEFT and RIGHT buttons and sends them over Wi-Fi. The heading still shows on the dashboard only, because the box's meter isn't driven.

## Try the demo

1. On GitHub, choose **Code → Download ZIP** and unzip it.
2. Double-click **`web/index.html`**.

The rotator in the demo is simulated, and nothing real moves.

## Building from source

On Windows, install [Python 3.12](https://www.python.org/downloads/) and double-click one of these. Python 3.10 to 3.13 works, and 3.14 doesn't.

| File | What it does |
|---|---|
| `flash.bat` | Builds the firmware and installs it over USB |
| `build.bat` | Builds the firmware only |
| `demo.bat` | Opens the demo |
| `preflight.bat` | Runs every check and builds both firmwares, without touching a device |

On other systems, install [PlatformIO](https://platformio.org/install) and run `pio run -t upload`.

<details>
<summary>Project layout and release steps</summary>

```text
src/main.cpp          Garage controller firmware
src/pins.h            Pin assignments
src/webui.h           Generated from web/. Don't edit it.
web/index.html        Dashboard
translator/           Optional translator firmware and its guides
docs/                 Guides, diagrams and screenshots
tools/                Build, test and release scripts
```

- After editing `web/index.html`, run `python tools/embed_web.py`. The `.bat` files do this for you.
- After changing a wiring diagram in the dashboard, run `python tools/export_diagrams.py`.
- `preflight.bat` also runs a C++ test if it finds g++, clang++ or Zig. Set `MERIDIAN_TEST_CXX` to point to a compiler somewhere else.

To make a release:

1. Set the same version in `src/main.cpp`, `web/index.html` (`DEMO_VER`), the badge in this file, and `CHANGELOG.md`. Preflight checks that they match.
2. Run `preflight.bat`.
3. Run `python tools/make_release.py`. The files to upload appear in `dist/`.

</details>

## Help

Start with [Troubleshooting](docs/TROUBLESHOOTING.md). If that doesn't solve it, [open an issue](https://github.com/Supergoldfish101/RotatorControl/issues). Please don't attach a settings backup.

## Licence and credits

© 2026 David Lee. Released under the [MIT License](LICENSE).

The firmware uses these libraries, which keep their own licences:

| Library | Licence |
|---|---|
| [ESPAsyncWebServer](https://github.com/ESP32Async/ESPAsyncWebServer) 3.12.0 | LGPL-3.0 |
| [AsyncTCP](https://github.com/ESP32Async/AsyncTCP) 3.5.0 | LGPL-3.0 |
| [WebSockets](https://github.com/Links2004/arduinoWebSockets) 2.7.3 (translator only) | LGPL-2.1 |
| [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) | LGPL-2.1 or later |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) 7.4.3 | MIT |

This is an independent project. It isn't affiliated with or endorsed by Yaesu, Hy-Gain, Waveshare or Espressif.

*73*
