# Wiring reference

Look things up here. If you're building one for the first time, follow the [Build guide](BUILD-GUIDE.md), which puts the same connections in a safe order with checks along the way.

- [Everything on one page](#everything-on-one-page)
- [Terminal table](#terminal-table)
- [How the motor circuit works](#how-the-motor-circuit-works)
- [How the position sensor works](#how-the-position-sensor-works)
- [CH3 to CH6 outputs](#ch3-to-ch6-outputs)
- [Other rotators](#other-rotators)
- [Things not to do](#things-not-to-do)

## Everything on one page

![Connection diagram for the 24 V supply, relay board and Yaesu G-450ADC](images/connection-diagram.svg)

## Terminal table

| From | To | Why |
|---|---|---|
| Supply + → fuse (3–5 A) | CH1 NO **and** CH2 NO | Motor positive |
| Supply − | CH1 NC **and** CH2 NC | Motor negative, and the brake |
| CH1 COM | Rotator pin 4 | Motor A |
| CH2 COM | Rotator pin 5 | Motor B |
| Fused + | VIN+ | Board power, 7–36 V DC |
| Supply − | VIN− | Board power return |
| 3V3 → 470 Ω | Rotator pin 2 | Feeds the sensor |
| Rotator pin 2 → 1 kΩ | IO4 | Reads the sensor |
| IO4 → 100 nF | GND | Filters noise. Mount it at the header. |
| Rotator pin 3 | GND | Sensor return |

Rotator pins 1 and 6 aren't used.

VIN+ is connected **after** the fuse, so pulling the fuse turns off the board as well as the motor. With the fuse out, you can still power the board from USB to set it up.

`IO4`, `GPIO4` and `GPIO 4` all mean the same pin. You can move the sensor to another pin from GPIO3 to GPIO10 in **Settings → Hardware & outputs**.

## How the motor circuit works

The G-450ADC has a DC motor with two wires. To reverse it, you swap which wire is positive. Two relays wired as an **H-bridge** do that.

![H-bridge with both relays at rest](images/h-bridge.svg)

- **Stopped:** both relays are off, both motor wires rest on 24 V negative, and the shorted motor brakes itself.
- **Clockwise:** CH1 switches pin 4 to positive.
- **Counter-clockwise:** CH2 switches pin 5 to positive.

Each relay lets go of one contact before it touches the other, so a single relay can't short the supply. The firmware never turns both on. Before any change it releases both relays and waits:

| Wait | Default | Where to change it |
|---|---|---|
| Contacts opening | 50 ms | Fixed |
| Before driving again | 150 ms | Settings → Motion |
| Before reversing | 600 ms | Settings → Motion |

The fuse is the last line of defence if a relay contact welds shut.

## How the position sensor works

The sensor is a variable resistor, about 0 to 500 Ω, that turns with the rotator. Only two of its terminals come out on the connector, so the controller adds a 470 Ω resistor and measures the voltage between them.

```text
 3V3 ───[ 470 Ω ]───┬─── pin 2 ───[ sensor 0–500 Ω ]─── pin 3 ─── GND
                    │
                  1 kΩ
                    │
 IO4 ───────────────┴───[ 100 nF ]─── GND
```

- At 0 Ω, IO4 sees about 0 V. At 500 Ω it sees about 1.70 V.
- The voltage doesn't rise in a straight line. Halfway through the travel it's already at about 67% of its final value.
- The firmware corrects that curve. The **Feedback curve ratio** adjusts the correction. Its default, 0.94, is 470 ÷ 500.

**Example.** One G-450ADC read 7 at the counter-clockwise end and 1933 at the clockwise end. Measured headings at 180° and 360° of travel fitted a ratio of about 1.04.

Pick **Linear 3-wire potentiometer divider** only if you've brought out all three terminals of a potentiometer and wired its ends to 3V3 and GND.

**If you built an early version with a 1 kΩ resistor to 3V3:** replace only that resistor with 470 Ω and capture both ends again. The old calibration no longer applies.

## CH3 to CH6 outputs

These relays are plain switches with no voltage of their own. What each one does depends on the profile you choose in **Settings → Hardware & outputs**.

![Wiring for the three output profiles](images/output-profiles.svg)

| Relay | 4-port | 2-port + 2 accessories | A/B + 3 accessories |
|---|---|---|---|
| CH3 | Antenna 1 | Antenna 1 | NC = antenna 1, NO = antenna 2 |
| CH4 | Antenna 2 | Antenna 2 | Accessory 1 |
| CH5 | Antenna 3 | Accessory 1 | Accessory 2 |
| CH6 | Antenna 4 | Accessory 2 | Accessory 3 |

**Behaviour to plan for**

- Antenna outputs are exclusive. Choosing one turns the others off.
- In the 4-port and 2-port profiles, pressing the selected antenna again turns it off. The A/B profile always has one antenna selected.
- The last antenna is remembered after a restart. Accessories always start **off**.
- All relays release during a power cut, restart or firmware update. An A/B selector goes to antenna 1 for that time.
- Changing the profile turns every output off.
- A rotator fault doesn't change these outputs.

**If your switch selects by grounding a wire,** put the supply's negative on the COM terminals instead of its positive. Nothing else changes.

## Other rotators

> **Only the DC-motor Yaesu G-450ADC has been built and used with this project.** The other entries in the dashboard's model list preset the travel range. They aren't a promise that the wiring works. Check your rotator's service manual before you connect anything.

| Rotator | Status |
|---|---|
| Yaesu G-450ADC, DC motor | **Supported** |
| Yaesu G-450A, G-450C, G-650A (AC motor) | Untested. Needs the AC wiring below. |
| Hy-Gain CD-45II, AR-40 | Untested. Needs the AC wiring below. Check the manual for a brake and for shared sensor wires. |
| Hy-Gain Ham-IV, T2X | **Not supported. Don't connect one.** |
| Anything else | Untested. It needs a reversible motor and a position sensor with its own wires. |

### Why the Ham-IV and T2X won't work

- **The sensor shares a wire with the motor.** [Hy-Gain's manual](https://cdn.shopify.com/s/files/1/0289/7782/3843/files/HAM-IVX.pdf) measures the sensor's moving contact at terminal 1. That's also the return for the 24 V AC motor windings and the brake. Connecting it here would put motor current on the controller's ground.
- **The brake has to be released first.** Its wedge brake locks the rotator until a solenoid is powered. This firmware doesn't control one, and driving the motor against a locked brake can damage the rotator.

### AC motors with three wires

This is **not** the H-bridge above, and it hasn't been tested. The firmware works the same way, but the contacts are wired differently. The motor runs from the rotator's own 24–26 V AC transformer. The board still needs its own DC supply.

| From | To |
|---|---|
| Transformer hot → fuse | CH1 COM **and** CH2 COM |
| CH1 NO | Clockwise winding |
| CH2 NO | Counter-clockwise winding |
| CH1 NC and CH2 NC | Leave empty |
| Transformer return | Motor common |

- Leave the motor's phasing capacitor where the manufacturer put it.
- Use the sensor circuit from this page **only** if you've measured that both sensor wires are separate from every motor and brake wire.

## Things not to do

- **Don't put 24 V, 12 V or 5 V on the sensor wires or the 40-pin header.** The chip's pins only tolerate 3.3 V.
- **Don't run a jumper from CH2 NO to CH1 COM.** An early design used one. With this firmware it shorts the supply.
- **Don't connect the Yaesu control box to the same motor wires.** To keep using its buttons, build the [translator](../translator/README.md).
- **Don't use the RS485 terminals for the sensor.** They're behind an isolated digital circuit that can't pass a varying voltage.
- **Don't power a 12 V antenna switch from the 24 V supply.**

---

Board documents from Waveshare: [product wiki](https://www.waveshare.com/wiki/ESP32-S3-Relay-6CH) and [schematic (PDF)](https://files.waveshare.com/wiki/ESP32-S3-Relay-6CH/ESP32-S3-Relay-6CH.pdf).
