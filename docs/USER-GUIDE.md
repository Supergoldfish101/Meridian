# User guide

How to use the controller once it's built and calibrated. If it isn't yet, start with the [Build guide](BUILD-GUIDE.md).

- [Turning the antenna](#turning-the-antenna)
- [Presets](#presets)
- [Bearing to another station](#bearing-to-another-station)
- [Antennas and accessories](#antennas-and-accessories)
- [Motor Lock and PIN](#motor-lock-and-pin)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [Put it on your phone](#put-it-on-your-phone)
- [Update the firmware](#update-the-firmware)
- [Back up and restore](#back-up-and-restore)
- [Settings](#settings)
- [Demo mode](#demo-mode)

![Control page](images/dashboard-control.png)

## Turning the antenna

| To do this | Do this |
|---|---|
| Go to a heading | Click or drag on the dial, or type a number and press **Go** |
| Turn by hand | Hold **CW** or **CCW**. It stops when you let go. |
| Stop | Press **Stop**, or the **Esc** key |

The rotator travels 450°, so some headings can be reached two ways. The controller always picks the shorter one. The striped parts of the travel bar show the overlap.

A move carries on if you close or minimize the dashboard. A held jog button stops when the window loses focus.

If you don't want a click on the dial to start a move, set **Settings → Station → Dial click** to **Set target only**.

## Presets

Press **Edit** in the Presets card, type a short name and a heading, and press **Save**. You can have up to 12. They're stored on the controller, so every device sees the same list.

## Bearing to another station

1. Enter your own grid square in **Settings → Station**, once.
2. Type the other station's 4- or 6-character grid square under **DX bearing** and press **Calc**.
3. Press **Rotate short path** or **Rotate long path**.

## Antennas and accessories

Press an antenna button to select it. In the 4-port and 2-port profiles, pressing it again turns it off. Accessory buttons turn on and off independently.

The selected antenna is remembered after a restart. Accessories always start off.

## Motor Lock and PIN

**PIN.** With a PIN set, each browser asks for it before it can move the antenna or change anything. Anyone on your network can still *view* the dashboard. Set or change it in **Settings → Security**.

**Motor Lock.** Press **Lock** on the Control page before anyone works near the antenna. It blocks every movement command from every device, and it stays on after a restart. **Stop** still works. You need to set a PIN before you can use it.

> Motor Lock is a software lock. Before anyone climbs, **turn off the 24 V supply and pull the fuse.**

## Keyboard shortcuts

| Key | Action |
|---|---|
| **←** **→** | Hold to turn counter-clockwise or clockwise |
| **Esc** or **Space** | Stop |
| **1**–**9** | Go to a preset |
| **G** | Type a heading |
| **P** | Park, if enabled |

## Put it on your phone

<img src="images/dashboard-phone.png" alt="Dashboard on a phone" width="260">

- **iPhone or iPad:** open the dashboard in Safari, tap **Share**, then **Add to Home Screen**.
- **Android:** open it in Chrome, open the menu and choose **Add to Home screen**.

Your phone has to be on your home Wi-Fi, or connected to it through a VPN.

## Update the firmware

1. Download the file ending in **`-update.bin`** from the [Releases page](https://github.com/Supergoldfish101/RotatorControl/releases). Don't use the `-full.bin` file here. If you build it yourself, use the `firmware.bin` that `build.bat` creates.
2. In **Settings → System**, choose the file and press **Flash firmware**.
3. Wait for the controller to restart.

Your settings and calibration are kept. The motor and all relays are off during the update. If the update fails, the old firmware keeps running, so you can simply try again.

## Back up and restore

**Settings → System → Download backup** saves your settings, calibration and presets to a file. Do this once everything works.

> **Keep the file private.** It contains your Wi-Fi password and PIN in plain text.

**Restore** replaces the current settings with the file's, including the PIN, and restarts the controller.

**Factory reset** erases everything, and `MERIDIAN-SETUP` comes back.

## Settings

The defaults suit a G-450ADC. Change one thing at a time, and watch the antenna when you test it.

### Motion

| Setting | Default | What it does |
|---|---|---|
| Deadband | 2° | How close counts as "arrived". |
| Coast / stop-early | 1° | Cuts the motor this far before the target, to allow for momentum. Raise it if the antenna overshoots. |
| Soft limit margin | 2° | Stops this far before each end of travel. |
| Max run time | 90 s | Stops with a fault if one move lasts longer. |
| Stall timeout | 5 s | Stops with a fault if the sensor doesn't change for this long. |
| Reversal dead-time | 600 ms | Pause before changing direction. |
| Contact settle before drive | 150 ms | Pause before the motor starts. |
| Auto-correct retries | 2 | Extra attempts if it stops outside the deadband. |

### Station

| Setting | Default | What it does |
|---|---|---|
| Callsign | Blank | Shown at the top of the dashboard. |
| Home grid square | Blank | Needed for bearings to other stations. |
| Enable Park, Park azimuth | Off, 0° | Adds a **Park** button that goes to a heading you choose. |
| Dial click | Rotate immediately | Whether a click on the dial starts a move. |
| Buzzer feedback | On | Beeps on arrival and on a fault. |

### Appearance

Pick a colour theme. **Night** is red, which is easier on dark-adapted eyes. The choice applies to every device.

**Calibration** is covered in the [Build guide](BUILD-GUIDE.md#11-calibrate-the-heading) and **outputs** in the [Wiring reference](WIRING.md#ch3-to-ch6-outputs).

## Demo mode

You can try the whole dashboard with no hardware. Download the project and double-click **`web/index.html`**. The rotator you see is simulated, and nothing real moves.

On a working controller, open `http://rotor.local/?sim=1`.
