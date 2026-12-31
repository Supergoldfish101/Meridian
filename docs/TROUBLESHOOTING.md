# Troubleshooting

Start with **Diagnostics** in the dashboard. It shows the live sensor reading, the current fault, the event log and the reason for the last restart.

- [Installing the firmware](#installing-the-firmware)
- [Wi-Fi and opening the dashboard](#wi-fi-and-opening-the-dashboard)
- [The rotator won't move](#the-rotator-wont-move)
- [Fault messages](#fault-messages)
- [The heading is wrong](#the-heading-is-wrong)
- [Forgotten PIN](#forgotten-pin)
- [Antenna switch and accessories](#antenna-switch-and-accessories)
- [Status light](#status-light)
- [Asking for help](#asking-for-help)

**If the antenna is moving and won't stop, turn off the 24 V supply.** Find the cause before you turn it on again.

## Installing the firmware

| Problem | Try this |
|---|---|
| No COM port appears | Use a USB-C cable that carries data, and plug it straight into the computer. |
| The board isn't found, or connecting times out | Hold **BOOT**, press and release **RESET**, let go of **BOOT**, then try again. Close any serial monitor that's using the port. |
| The connection drops partway through | Check that the command includes `--no-stub` and `--baud 115200`. |
| `Python 3.10-3.13 not found` | Install [Python 3.12](https://www.python.org/downloads/). You can keep a newer version alongside it. |
| `flash.bat` fails in a folder with a very long path | Move the project to a short path such as `C:\meridian`. |
| It installed, but nothing happens | Press **RESET**. |

## Wi-Fi and opening the dashboard

| Problem | Try this |
|---|---|
| `MERIDIAN-SETUP` doesn't appear | Check that the Wi-Fi antenna is attached. Wait 30 seconds after power-up. A controller that already knows your Wi-Fi only shows this network when it can't connect at startup. |
| `MERIDIAN-SETUP` came back | The controller can't join your Wi-Fi. Check the password, and that the network is 2.4 GHz. It retries by itself about every 90 seconds. |
| `rotor.local` doesn't open | Type the full address, `http://rotor.local`. If that fails, use the IP address from your router's device list. |
| You can't find the IP address | Connect USB and open a serial monitor at 115200 baud, then press **RESET**. The controller prints its address when it connects. |
| "Link lost" appears often | The signal is weak. Check the signal bars, move the antenna outside a metal enclosure, or bring an access point closer. |
| You set a wrong static IP address | Turn off your router's Wi-Fi, then restart the controller. After about 20 seconds `MERIDIAN-SETUP` appears. Join it and switch back to DHCP. |

## The rotator won't move

Work down this list:

1. **Is it locked?** If the status says **Locked**, press **Lock** on the Control page and enter your PIN.
2. **Is there a fault?** Read the message, find it below, fix the cause and press **Clear fault**.
3. **Is it calibrated?** Diagnostics should say **Calibration: ready**. Until both ends are captured, only the raw jog buttons in **Settings → Calibration** work.
4. **Does a relay click?** If so, the controller is working. Check the fuse, the 24 V supply and the wires on NO, NC and COM.
5. **Does the motor hum or twitch?** 24 V negative may be missing from an NC terminal. Both NC terminals need it.

## Fault messages

A fault stops the motor and stays until you clear it. The antenna and accessory outputs don't change.

| Message | What it means | What to check |
|---|---|---|
| `stall — no rotation sensed` | The motor was on for about 5 seconds and the sensor didn't change. | The fuse, a jammed or iced rotator, the sensor wiring. It's normal if you hold raw jog at the end of travel. |
| `max run time exceeded` | One move lasted longer than the limit, 90 seconds by default. | A supply voltage that's too low. If your rotator is just slow, raise **Max run time** in Settings → Motion. |
| `position out of range — check calibration` | The heading went past a calibrated end while moving. | Capture both ends again. |
| `feedback outside calibrated range` | The sensor reading doesn't fit the calibration. | Usually a loose sensor wire. If Raw ADC is near 4095, the circuit is open. If you changed the wiring, recalibrate. |

If you can't clear a fault long enough to recalibrate, use **Clear fault for calibration** and the raw jog buttons in **Settings → Calibration**. They ignore the old calibration.

## The heading is wrong

| Problem | Fix |
|---|---|
| The antenna turns the opposite way | Tick **Invert direction** in Settings → Calibration, save, then capture both ends again. |
| Every heading is off by the same amount | Correct **Azimuth at CCW stop**. |
| The ends are right but the middle is off | Adjust **Feedback curve ratio**. See [Fine-tune the middle](BUILD-GUIDE.md#fine-tune-the-middle). |
| It's off by a steady 10–20° against a compass | You may be comparing magnetic with true north. |
| The heading jumps when you transmit | Radio energy is getting into the sensor wire. Add ferrite turns at the controller, move the cable away from feedlines, and check that the 100 nF capacitor is right at the header. |
| The heading wanders all the time | A loose sensor connection, or a missing capacitor. |
| It stops short, then nudges back and forth | Raise **Coast** in Settings → Motion, or raise **Deadband** slightly. |

## Forgotten PIN

There's no way to look it up. You have to clear the controller's settings over USB, which also removes the Wi-Fi details, calibration and presets. **You'll need to calibrate again**, unless you have a backup to restore.

A backup restores the PIN it was made with. If that's the PIN you've forgotten, open the backup in a text editor and look for `"pin"` near the end.

Unplug the 24 V supply and connect USB. Then use one of these.

**With the reset file.** Download the file with `reset-settings` in its name from the [Releases page](https://github.com/Supergoldfish101/RotatorControl/releases) into the same folder as `esptool.exe`. Change `COM5` to your port and run:

```powershell
.\esptool.exe --chip esp32s3 --port COM5 --baud 115200 --no-stub write-flash 0x670000 meridian-garage-reset-settings-0x670000.bin
```

Press **RESET**. `MERIDIAN-SETUP` appears again.

**If you built the firmware yourself.** Run this in the project folder:

```powershell
py -3.12 -m platformio run -t erase
```

Then run `flash.bat`. This command can't use the `--no-stub` option, so on some boards the USB connection drops before it finishes. If that happens, use the reset file.

## Antenna switch and accessories

| Problem | Fix |
|---|---|
| The wrong antenna is selected | Compare the wiring with the [output table](WIRING.md#ch3-to-ch6-outputs) for your profile. |
| Relays click but the switch doesn't respond | Check the switch's own supply and fuse, and whether it selects by voltage or by grounding. |
| An accessory button is missing | Give it a name in Settings → Hardware & outputs. |
| The A/B selector goes to antenna 1 by itself | Normal during a restart, power cut or firmware update. |

## Status light

| Light | Meaning |
|---|---|
| Amber, steady | Setup network is on |
| Blue, blinking | Not connected to Wi-Fi |
| Green, dim | Connected and idle |
| Amber, blinking | The rotator is turning |
| Red, blinking | Fault |

## Asking for help

[Open an issue](https://github.com/Supergoldfish101/RotatorControl/issues) and include:

- the firmware version, from the bottom of the dashboard
- your rotator's exact model, and whether its motor is AC or DC
- the fault message, and the last lines of the event log
- the Raw ADC reading at each end of travel
- a photo of the wiring

**Don't attach a settings backup.** It contains your Wi-Fi password and PIN.
