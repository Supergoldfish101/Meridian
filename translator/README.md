# Translator — use your Yaesu control box over Wi-Fi

**This is optional.** The garage controller works on its own. Build this only if you want the LEFT and RIGHT buttons on your Yaesu G-450ADC control box to turn the antenna as well.

The translator is a small ESP32-C3 board that plugs into the back of the control box. When you hold a button, it tells the garage controller to turn, over Wi-Fi. It never drives the motor itself.

```text
 SHACK                                             GARAGE              TOWER
 Yaesu control box ── plug ── Translator ))) Wi-Fi ((( MERIDIAN ── 4 wires ── Rotator
```

**The meter on the control box won't move.** This version only reads the buttons. Use the dashboard to see the heading.

Finish and test the [garage controller](../docs/BUILD-GUIDE.md) first.

## Parts

| Qty | Part |
|---|---|
| 1 | ESP32-C3 SuperMini board, with USB-C |
| 2 | PC817 optocoupler, or equivalent |
| 2 | 3.3 kΩ resistor, 0.5 W |
| 2 | 1N4148 diode |
| 1 | 6-pin plug that fits the back of the control box |
| 1 | USB-C cable that carries data, and a 5 V USB supply |

You don't need to open the Yaesu control box.

## 1. Install the firmware

Do this with only the USB cable connected.

**With the ready-made file.** Download the file with `translator` in its name from the [Releases page](https://github.com/Supergoldfish101/RotatorControl/releases). Set up esptool as described in the [Build guide](../docs/BUILD-GUIDE.md#option-a-use-the-ready-made-file), then run this with your own port number:

```powershell
.\esptool.exe --chip esp32c3 --port COM5 --baud 115200 --no-stub write-flash 0x0 meridian-translator-v1.2.0-full.bin
```

**Or build it yourself.** Double-click `flash.bat` in this folder. It needs Python 3.10 to 3.13.

If the board isn't found, hold its **BOOT** button, press and release **RST**, let go of **BOOT**, and try again.

## 2. Connect it to your network

1. In the garage dashboard, open **Settings → Hardware & outputs**, set **Install mode** to **Yaesu control box (translator)** and save. This only adds a status label to the dashboard.
2. Join the Wi-Fi network **`MERIDIAN-HEAD`** with the password **`meridian`**.
3. Browse to **`http://192.168.4.1`**.
4. Under **Garage controller**, enter the garage controller's name, `rotor.local`, and its PIN if you set one. Press **Save garage**.
5. Under **Network**, enter the same Wi-Fi details the garage controller uses and press **Save & join**.

The board's blue light stays on when it's linked, and the garage dashboard shows **Shack box linked**.

> **This setup page has no password.** Anyone on your network can open it and change its settings. It doesn't show your saved Wi-Fi password or PIN.

## 3. Wire it up

Follow [WIRING.md](WIRING.md). It includes a check to do before you restore the motor fuse.

## Using it

| You do this | This happens |
|---|---|
| Hold LEFT or RIGHT | The antenna turns until you let go |
| Hold a button during a move to a heading | The move is cancelled and the button takes over |
| Press a button while Motor Lock is on | Nothing |
| Press a button while Wi-Fi is down | Nothing. If you lose Wi-Fi while holding a button, the motor stops by itself. |

## Status light

| Light | Meaning |
|---|---|
| On | Linked to the garage controller |
| Slow blink | On Wi-Fi, still looking for the garage controller |
| Fast blink | Setup network is on |

## Problems

| Problem | Try this |
|---|---|
| It never links | Use the garage controller's IP address instead of `rotor.local`. Check that the PIN is right. |
| LEFT and RIGHT are swapped | Tick **Invert LEFT/RIGHT** on the setup page. |
| You changed the garage PIN | Enter the new one on the translator's page, at `http://meridian-head.local`. |
| Buttons do nothing, but it's linked | Check whether Motor Lock is on and whether the garage controller is calibrated. |

Updates are over USB only. Repeat step 1. Your Wi-Fi and garage settings are kept.

## For developers

The translator is a WebSocket client of the garage controller's `/ws`, as described in the [API](../docs/API.md#websocket). It introduces itself with `{"c":"hello","role":"head","model":"yaesu-g450"}` and repeats the jog message every 400 ms while a button is held.
