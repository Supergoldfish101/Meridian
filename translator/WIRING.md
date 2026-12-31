# MERIDIAN Head — safe button-sense wiring

This optional ESP32-C3 is a Wi-Fi remote for the original Yaesu G-450ADC
LEFT/RIGHT buttons. It does not drive the rotator motor, and this revision does
not emulate the analog meter.

Use a dummy 6-pin plug in the rear of the Yaesu control box. Never connect this
pigtail to the rotator; the garage Waveshare owns the real motor and feedback
potentiometer.

## Supported connections

| Yaesu pin | Translator connection |
|---|---|
| 1 | No connection |
| 2 | **No connection** — analog-meter circuit |
| 3 | **No connection** — analog-meter circuit |
| 4 | Isolated polarity-sense input A below |
| 5 | Isolated polarity-sense input B below |
| 6 | No connection |

The box produces about 22 V DC across pins 4–5 while LEFT or RIGHT is held;
the polarity reverses for the other button. Idle is approximately 0 V.

## Isolated LEFT/RIGHT sensing

Use two PC817 optocouplers. The Yaesu side and ESP side have no shared ground.
Each series diode blocks the reverse-polarity branch and protects its opto LED.

```text
Yaesu side (floating)                         ESP32-C3 side

pin 4 ── 3.3 kΩ 0.5 W ──|>|── PC817-A LED ── pin 5
                                      collector ── GPIO3 (INPUT_PULLUP)
                                      emitter   ── ESP GND

pin 5 ── 3.3 kΩ 0.5 W ──|>|── PC817-B LED ── pin 4
                                      collector ── GPIO2 (INPUT_PULLUP)
                                      emitter   ── ESP GND
```

The two `|>|` parts are 1N4148 or 1N400x diodes and point in the same direction
as the optocoupler LED in their respective branch. At 22 V, each active branch
draws roughly 6 mA and dissipates about 0.12 W in its resistor.

Firmware default is GPIO3 = RIGHT/CW and GPIO2 = LEFT/CCW. If movement is
reversed, enable **Invert LEFT/RIGHT** on the translator setup page.

## Analog meter: intentionally unsupported

Leave Yaesu pins 2 and 3 disconnected. They are not logic-level signals and
must not be connected to an ESP GPIO, ESP ground, or a supply-referenced I2C
digital potentiometer. In particular, an MCP4018 does not provide galvanic
isolation: its analog terminals must remain between its VSS and VDD rails.

The previous experimental digital-pot/PWM instructions have been removed
because the control box's exact meter interface and isolation requirements need
to be characterized before a safe emulator can be specified. Use the MERIDIAN
web dashboard as the heading display.

## Power-up check

1. Keep the garage motor fuse pulled and keep the Yaesu pigtail unplugged.
2. Verify there is no continuity between either Yaesu-side opto branch and ESP
   ground or USB ground.
3. Power the ESP from USB. Join `MERIDIAN-HEAD` using WPA2 password `meridian`.
4. Configure Wi-Fi, `rotor.local`, and the garage control PIN.
5. With the Yaesu box powered but still disconnected from the rotator, measure
   pins 4–5: near 0 V idle and opposite-polarity ~22 V for LEFT versus RIGHT.
6. Plug in the translator pigtail. Confirm the translator status page reports
   LEFT and RIGHT correctly before restoring the garage motor fuse.

Never parallel the Yaesu box onto the motor or feedback wires used by the
garage controller.
