#pragma once
// ---------------------------------------------------------------
// Waveshare ESP32-S3-Relay-6CH pin map
// Relays are driven active-HIGH through optocouplers.
// ---------------------------------------------------------------
#define PIN_RELAY_CH1   1     // H-bridge CW half  (energised: pin 4 → 24 V+)
#define PIN_RELAY_CH2   2     // H-bridge CCW half (energised: pin 5 → 24 V+)
#define PIN_RELAY_CH3   41    // configurable antenna/output relay
#define PIN_RELAY_CH4   42    // configurable antenna/accessory relay
#define PIN_RELAY_CH5   45    // configurable antenna/accessory relay
#define PIN_RELAY_CH6   46    // configurable antenna/accessory relay
#define PIN_RGB_LED     38    // WS2812 status LED
#define PIN_BUZZER      21    // onboard buzzer (PWM tone)
#define PIN_ADC_DEFAULT 4     // GPIO4 = ADC1_CH3 — protected divider sense node
                              // (configurable in Settings → Hardware; use any free GPIO3–GPIO10)

#define PIN_R_CW     PIN_RELAY_CH1
#define PIN_R_CCW    PIN_RELAY_CH2
