# Build guide

This guide takes you from a box of parts to an antenna you can turn from any phone or computer on your home network. Follow the steps in order. Each one ends with a check, so you find a mistake before it reaches the motor.

**Contents**

1. [Check that your rotator is the right kind](#1-check-that-your-rotator-is-the-right-kind)
2. [Read the safety rules](#2-read-the-safety-rules)
3. [Gather the parts](#3-gather-the-parts)
4. [See how it fits together](#4-see-how-it-fits-together)
5. [Install the firmware on the bench](#5-install-the-firmware-on-the-bench)
6. [Connect it to your Wi-Fi](#6-connect-it-to-your-wi-fi)
7. [Identify the rotator wires](#7-identify-the-rotator-wires)
8. [Wire the controller](#8-wire-the-controller)
9. [Check the wiring before motor power](#9-check-the-wiring-before-motor-power)
10. [Make the first movement](#10-make-the-first-movement)
11. [Calibrate the heading](#11-calibrate-the-heading)
12. [Test it properly](#12-test-it-properly)
13. [Add an antenna switch or accessories](#13-add-an-antenna-switch-or-accessories) (optional)
14. [Finish the installation](#14-finish-the-installation)

If something doesn't match what you see, go to [Troubleshooting](TROUBLESHOOTING.md).

---

## 1. Check that your rotator is the right kind

This project is built for the **DC-motor Yaesu G-450ADC**. It uses four wires, on pins 2, 3, 4 and 5 of the round connector.

Older members of the G-450 family look the same but have a **24 V AC motor**. The wiring in this guide is wrong for those. Yaesu changed the G-450ADC to a 20 V DC, four-wire system [around 2019](https://www.dxengineering.com/parts/ysu-g-450adc). Check the label on the control box and the manual for your unit before you buy anything.

Have a different rotator? Read [Other rotators](WIRING.md#other-rotators) first. None of them have been tested, and the Hy-Gain Ham-IV and T2X must **not** be connected this way.

## 2. Read the safety rules

- **Keep the motor fuse out** until this guide tells you to put it in.
- **Turn the supply off and unplug it** before you change any wiring.
- **Watch the antenna** whenever you move it during setup. Have a second person watch if you can't see it yourself.
- **Keep people, ladders and ropes clear** of the antenna and mast. The controller can start the motor from another room.
- **Never connect the Yaesu control box and this controller to the rotator at the same time.** Both would drive the same motor.
- **Never put motor voltage on the sensor wires** (pins 2 and 3). It destroys the position sensor, and that means taking the rotator down.
- **Leave a loop of coax** long enough for the rotator's full 450° of travel, so it never pulls tight.
- **Treat the rotator cable like a feedline in a storm.** Ground it properly and disconnect it when lightning is likely.

The firmware stops the motor if it stalls, runs too long, or loses contact with the button you're holding. Those protections only work when the wiring and calibration are right, and they don't replace the fuse.

## 3. Gather the parts

### Parts

| Qty | Part | What to look for |
|---|---|---|
| 1 | [Waveshare ESP32-S3-Relay-6CH](https://www.waveshare.com/wiki/ESP32-S3-Relay-6CH) | The six-relay controller board. Its radio has no built-in antenna, so make sure you have one that fits. |
| 1 | 24 V DC power supply | Rated for 5 A or more, so that a fault blows the fuse. A 13.8 V shack supply turns the motor slowly and weakly, so don't use one. |
| 1 | Fuse, 3–5 A, with holder | Goes in the 24 V positive wire, close to the supply. |
| 1 | 470 Ω resistor, ¼ W | Feeds the position sensor. |
| 1 | 1 kΩ resistor, ¼ W | Protects the controller's input. |
| 1 | 100 nF ceramic capacitor | Often marked `104`. Filters noise. |
| 1 | Four-conductor rotator cable | 20 AWG for runs under about 125 ft (38 m), 18 AWG for longer runs. |
| — | Hook-up wire, 18 AWG | For the 24 V wiring and jumpers. |
| — | Thin wire or jumper leads with **male** pins | For the board's 40-pin header, which has sockets. |
| 1 | USB-C cable that carries **data** | Charge-only cables won't work for installing the firmware. |
| 2–4 | Snap-on ferrites, mix 31 | Keep your transmitter out of the sensor wiring. |
| 1 | Dry enclosure | If the controller will sit in a garage or shed. |

You only need these for an antenna switch:

| Part | What to look for |
|---|---|
| Separate power supply | The voltage your switch needs, often 11–15 V DC. **Don't use the 24 V motor supply.** It can burn out a 12 V switch. |
| Fuse, about 1 A | For that supply. |

### Tools

- Multimeter that measures resistance and DC voltage
- Wire strippers and a small screwdriver
- Soldering iron, for the two resistors and the capacitor
- Computer with a USB port. The steps here are for Windows.

## 4. See how it fits together

```text
 Phone or computer  )))  Wi-Fi  (((  Controller  ───── 4 wires ─────  Rotator
    in the shack                    in the garage                    on the tower
                                         │
                                    24 V supply
```

The controller sits near the tower. It drives the motor, reads the position sensor and serves the web page you use to turn the antenna. Nothing runs in the cloud and there is no app to install.

![Connection diagram](images/connection-diagram.svg)

Three circuits matter:

- **Power.** One fused 24 V supply runs the motor and the board.
- **Motor.** Relays CH1 and CH2 reverse the motor by swapping which wire is positive. When both are off, both motor wires sit on 24 V negative, and that brakes the motor.
- **Position sensor.** Inside the rotator is a variable resistor that goes from about 0 to 500 Ω as it turns. The controller reads it on the pin marked **IO4**.

[Wiring reference](WIRING.md) explains each circuit in more detail.

## 5. Install the firmware on the bench

Do this at your desk, with **only the USB cable** connected. The board runs from USB power, so you don't need the 24 V supply yet.

Attach the Wi-Fi antenna to the board first.

There are two ways to install. Option A is easier. Option B is for people who want to change the code.

### Option A: use the ready-made file

1. Open the [Releases page](https://github.com/Supergoldfish101/RotatorControl/releases) and download the file whose name ends in **`-full.bin`** and contains `garage`.
2. Download [esptool from Espressif](https://github.com/espressif/esptool/releases), the company that makes the chip. On Windows choose the file ending in `windows-amd64.zip` and unzip it.
3. Put the `.bin` file in the same folder as `esptool.exe`.
4. Connect the board to the computer with the USB-C cable.
5. Open **Device Manager**, expand **Ports (COM & LPT)** and note the port number, such as `COM5`. If you're not sure which one it is, unplug the board and see which entry disappears.
6. In File Explorer, open the folder with `esptool.exe`, click the address bar, type `powershell` and press Enter.
7. Run this command. Change `COM5` to your port and the file name to the one you downloaded:

   ```powershell
   .\esptool.exe --chip esp32s3 --port COM5 --baud 115200 --no-stub write-flash 0x0 meridian-garage-v1.6.5-full.bin
   ```

   Keep `--no-stub` in the command. Without it, this board can drop its USB connection partway through.

8. Wait for the message that the hash was verified, then press the board's **RESET** button.

### Option B: build it yourself

1. Install [Python 3.12](https://www.python.org/downloads/). Versions 3.10 to 3.13 work. **3.14 does not**, because the build system doesn't support it yet.
2. Download this project from GitHub (**Code → Download ZIP**) and unzip it to a short path such as `C:\meridian`.
3. Connect the board with the USB-C cable.
4. Double-click **`flash.bat`**.

The first run downloads the compiler, so it takes a while. When it finishes, the window says `FLASHED`.

On macOS or Linux, install [PlatformIO](https://platformio.org/install) and run `pio run -t upload` in the project folder.

### If the board isn't found

Put it into download mode: hold **BOOT**, press and release **RESET**, then let go of **BOOT**. Try the install again, and press **RESET** when it's done.

### Check

- The status light glows **steady amber**.
- A Wi-Fi network called **`MERIDIAN-SETUP`** appears on your phone.

## 6. Connect it to your Wi-Fi

The board only uses **2.4 GHz** Wi-Fi. If your router has separate names for 2.4 and 5 GHz, use the 2.4 GHz one.

1. On a phone or laptop, join **`MERIDIAN-SETUP`** with the password **`meridian`**. If the phone warns that there's no internet, choose to stay connected.
2. The dashboard usually opens by itself. If it doesn't, browse to **`http://192.168.4.1`**.
3. Go to **Settings → Security**, type a PIN of 4 to 8 digits and press **Set PIN**.

   ![Security settings](images/settings-security.png)

   > **Don't skip the PIN.** The setup password is the same on every controller and is printed in this guide, and the setup network comes back whenever the controller starts up and can't join your Wi-Fi. Without a PIN, anyone who can reach the controller can turn your antenna, replace the firmware, or download a backup that contains your Wi-Fi password.

4. In **Settings → Station**, enter your callsign and your grid square, then press **Save station**. The grid square is used to work out bearings to other stations.
5. In **Settings → Network**, press **Scan networks**, pick your network, type its password and press **Save network**.

   ![Network settings](images/settings-network.png)

6. The controller restarts and `MERIDIAN-SETUP` disappears. Put your phone or laptop back on your normal Wi-Fi.
7. Browse to **`http://rotor.local`**. Type the `http://` part, because some browsers assume `https`.

If `rotor.local` doesn't open, look for a device called `rotor` in your router's list of connected devices and use its IP address. Some Android phones can't open `.local` addresses.

If you mistyped the Wi-Fi password, wait about 20 seconds. `MERIDIAN-SETUP` comes back and you can try again.

### Check

- The dashboard opens on your normal Wi-Fi.
- The status light is **dim green**.

The dashboard asks you to capture calibration endpoints and won't turn the rotator yet. That's expected.

## 7. Identify the rotator wires

**Disconnect the rotator cable from the Yaesu control box.** Work only with the loose end of the cable.

If you can see the pin numbers on the plug, use them. Otherwise, set your multimeter to resistance and measure between pairs of wires:

| What you measure | What it is | Rotator pins |
|---|---|---|
| About 0.5–5 Ω, plus the cable's own resistance | The motor | 4 and 5 |
| Somewhere from 0 to 500 Ω | The position sensor | 2 and 3 |
| No connection between a motor wire and a sensor wire | Correct, the two are separate | — |

If the rotator is parked near its counter-clockwise end, the sensor can also read close to 0 Ω, which looks like the motor. If you can't tell the pairs apart, use the pin numbers, or reconnect the Yaesu box, turn the rotator to about the middle of its travel, disconnect the box again and re-measure.

Within a pair, the order isn't critical. Swapping the motor wires only reverses the direction, and you check that in step 10. The sensor is a plain variable resistor, so it works either way round.

Write down what you find and keep it with the controller:

| Rotator pin | Job | Your wire colour |
|---|---|---|
| 2 | Position sensor | |
| 3 | Position sensor return | |
| 4 | Motor A | |
| 5 | Motor B | |

### Check

You have two labelled pairs, and there's no connection between them.

## 8. Wire the controller

**Everything is unplugged and the fuse is out.** Unplug the USB cable too.

Each relay has three screw terminals: **NO**, **COM** and **NC**. Follow the labels printed on the board, because their order may not match the drawing.

### 24 V positive

1. Supply **+** to the fuse holder.
2. Other side of the fuse holder to **CH1 NO**.
3. Jumper wire from **CH1 NO** to **CH2 NO**.
4. Wire from the same fused positive to **VIN+**.

### 24 V negative

5. Supply **−** to **CH1 NC**.
6. Jumper wire from **CH1 NC** to **CH2 NC**.
7. Wire from the same negative to **VIN−**.

### Motor

8. Rotator **pin 4** to **CH1 COM**.
9. Rotator **pin 5** to **CH2 COM**.

### Position sensor

The 40-pin header has two rows of 20 sockets. The three you need are all on the row that starts with **5V**. Use the printed labels to find them. The positions below come from [Waveshare's schematic](https://files.waveshare.com/wiki/ESP32-S3-Relay-6CH/ESP32-S3-Relay-6CH.pdf) and are there to double-check:

| Label | Position, counting from the 5V end |
|---|---|
| 3V3 | 4, 5 or 11 |
| GND | 3, 8, 13 or 18 |
| IO4 | 15 |

> **Never use the 5V socket for the sensor.** The chip's pins are damaged by more than 3.3 V.

10. **3V3** to one end of the **470 Ω** resistor. Other end of the resistor to rotator **pin 2**.
11. Rotator **pin 2** also goes to one end of the **1 kΩ** resistor. Other end of that resistor to **IO4**.
12. **100 nF** capacitor between **IO4** and **GND**. Mount it right at the header with short leads.
13. Rotator **pin 3** to **GND**.

```text
 3V3 ───[ 470 Ω ]───┐
                    ├─── rotator pin 2
 IO4 ──┬─[ 1 kΩ ]───┘
       │
     100 nF
       │
 GND ──┴──────────────── rotator pin 3
```

Don't use the RS485 terminals for the sensor. They look handy, but that circuit can't pass the sensor's voltage.

### Check

Gently tug every wire. None should move, and no loose strands should touch a neighbouring terminal.

## 9. Check the wiring before motor power

### With everything unplugged

Set the multimeter to resistance:

| Measure between | You should see |
|---|---|
| CH1 COM and CH1 NC | Near 0 Ω |
| CH2 COM and CH2 NC | Near 0 Ω |
| CH1 NO and CH1 NC | **Not** near 0 Ω. The number may climb as you watch. |
| CH1 COM and CH1 NO | **Not** near 0 Ω |
| 3V3 and GND on the header | **Not** near 0 Ω |

If any of the last three rows shows a short, stop and find it.

### With USB power only

Keep the fuse out and plug in the USB cable. A phone charger works, since the controller is already on your Wi-Fi.

1. Open the dashboard and go to **Diagnostics**.
2. Find **Raw ADC**. This is the sensor reading.

   ![Diagnostics](images/diagnostics.png)

| Raw ADC | Meaning |
|---|---|
| Steady, anywhere from 0 to about 2300 | The sensor is connected. |
| Near 4095 | The sensor circuit is open. Check pins 2 and 3 and the 470 Ω resistor. |
| Exactly 0 and it stays there | Either the rotator is at its counter-clockwise end, which is normal, or IO4 is shorted to GND. Unplug pin 2. The reading should jump to about 4095. |
| Jumping around by hundreds | A loose connection, or the capacitor is missing. |

The numbers in this guide's screenshots come from demo mode and are higher than yours will be.

### Check

Raw ADC is steady and in range. **Don't go on until it is.** The controller needs this reading to know that the antenna is moving.

## 10. Make the first movement

This step finds out which way the motor turns. Get it right **before** you calibrate, or every heading will be backwards.

1. Unplug the USB cable.
2. With the 24 V supply off, insert the fuse.
3. Make sure the antenna is clear and someone can see it.
4. Turn the supply on and keep a hand near its switch. The motor should not move. If it does, turn the supply off and go back to step 8.
5. Open the dashboard, enter your PIN if it asks, and go to **Settings → Calibration**.
6. Set **Rotator model** to **Yaesu G-450ADC / DC series** and **Feedback wiring** to **Stock 2-wire rheostat + 470 Ω (corrected)**. Press **Save calibration**.
7. Under **Raw jog**, tap **CW** for about a second and let go.

![Calibration settings](images/settings-calibration.png)

Seen **from above**, the antenna should turn clockwise: from north towards east.

| What happened | What to do |
|---|---|
| Turned clockwise | Go to step 11. |
| Turned counter-clockwise | Tick **Invert direction**, press **Save calibration** and tap **CW** again. |
| Relay clicked but nothing moved | Turn off the supply. Check the fuse, and the wires on NO, NC and COM. |
| Moved, but **RAW ADC** didn't change | Turn off the supply. Check the sensor wiring in step 8. |
| A red fault appeared | Press **Clear fault for calibration**, then see [Fault messages](TROUBLESHOOTING.md#fault-messages). |

### Check

**CW** turns the antenna clockwise, **CCW** turns it counter-clockwise, and **RAW ADC** changes both ways. It doesn't matter whether the number goes up or down.

## 11. Calibrate the heading

The controller learns the two ends of the rotator's travel and works out every heading between them. Stay in **Settings → Calibration**.

> The raw jog buttons ignore position limits on purpose, so you can reach the ends. Watch the antenna and the coax the whole way.

1. Hold raw jog **CCW** until the rotator reaches its counter-clockwise stop, then let go straight away.
2. Wait for **RAW ADC** to settle and press **Capture CCW end**.
3. Hold raw jog **CW** until it reaches the clockwise stop, then let go. This is the full 450° and takes over a minute.
4. Wait for the reading to settle and press **Capture CW end**.
5. In **Azimuth at CCW stop**, enter the compass direction the antenna points when it's at the **counter-clockwise** stop. It's **180** if your rotator was installed with its stop facing south, which is common. Otherwise enter the real direction.
6. Leave **Total travel** at **450**.
7. Press **Save calibration**.

If you hold the button at a stop for more than about five seconds, the controller reports `stall — no rotation sensed`. That's the protection working. Press **Clear fault for calibration** and capture the end as normal.

If the motor stops partway with `max run time exceeded`, clear the fault and hold the button again to continue.

**Use true directions, not magnetic ones.** Bearings to other stations are based on true north. If you use a compass, correct it for your local magnetic declination.

### Fine-tune the middle

The two ends are now exact, but headings in between can be off by a few degrees because sensors vary.

1. Turn the antenna to a direction you can verify, somewhere near the middle of its travel.
2. Compare it with the dashboard.
3. If the dashboard shows **less** travel than the antenna has really made, raise **Feedback curve ratio** a little, for example from 0.94 to 0.98. If it shows **more**, lower it.
4. Press **Save calibration** and compare again. You don't need to recapture the ends.

### Check

**Diagnostics** shows **Calibration: ready**, and the dial matches the antenna.

## 12. Test it properly

Do these while watching the antenna:

1. **Short move.** Type a heading about 30° away and press **Go**. The antenna should stop within a couple of degrees and the controller should beep.
2. **Stop.** Start a longer move and press **Stop**. The motor must stop at once. Try the **Esc** key too.
3. **Hold to jog.** On the **Control** page, hold **CW**, then let go. It should stop when you release.
4. **Full travel.** Move to a heading near each end and watch the coax the whole way.
5. **Motor Lock.** Press **Lock** and try to move. Nothing should happen. Press it again to unlock.
6. **Power cut.** Turn the supply off and on. The heading should be the same as before.

If the antenna overshoots and hunts back and forth, raise **Coast** a little in **Settings → Motion**.

## 13. Add an antenna switch or accessories

Relays CH3 to CH6 are free for your own use. Skip this step if you don't need them.

1. In **Settings → Hardware & outputs**, choose the **CH3–CH6 output profile** that matches your equipment and press **Save hardware**. Do this **before** you connect anything.
2. Turn off all power, then wire the outputs for that profile.

![Output profiles](images/output-profiles.svg)

| Profile | Use it for |
|---|---|
| **4-port antenna switch** | A remote coax switch with up to four antennas |
| **2-port antenna switch + 2 accessories** | Two antennas, plus two things you switch on and off |
| **A/B selector on CH3 + 3 accessories** | A two-way selector that is always on one antenna or the other |

- Use a **separate, fused supply** at the voltage your switch needs. Keep it off the 24 V motor supply.
- Stay within the relay ratings: **10 A at 30 V DC or 250 V AC**. Don't bring mains voltage into this enclosure unless you're qualified to do it.
- If your switch selects an antenna by **grounding** a wire, connect the supply's negative to the COM terminals instead of the positive.
- Give each output a name in the same settings card. An accessory with no name is hidden from the Control page.

**Never transmit while switching antennas.** The controller doesn't know when you're transmitting.

### Check

With the radio off, each button switches the output you expect and no other.

## 14. Finish the installation

- [ ] Mount the controller in a dry enclosure, with the cables clamped so they can't pull on the terminals.
- [ ] Wind several turns of the rotator cable and the DC leads through ferrites at the controller.
- [ ] Bond the rotator cable's shield and the mast to your station ground.
- [ ] Check the dashboard's signal bars with the enclosure closed.
- [ ] Reserve the controller's IP address in your router so it doesn't change.
- [ ] Transmit on each band at low power and confirm that the heading doesn't jump.
- [ ] Download a backup from **Settings → System** and **keep it private**. It contains your Wi-Fi password and PIN.
- [ ] Put your wire-colour table inside the lid.

Your controller should only be reachable from your own network. **Don't forward a port to it from the internet.** To use it away from home, connect to your home network through a VPN.

**Next:** the [User guide](USER-GUIDE.md) covers everyday use, and the [translator guide](../translator/README.md) explains how to keep using the buttons on your Yaesu control box.
