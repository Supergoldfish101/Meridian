#pragma once
// ---------------------------------------------------------------
// ESP32-C3 SuperMini pin map (Config B shack translator)
// Opto collectors are open-collector, pulled up on the ESP.
// Active LOW = Yaesu LEFT/RIGHT held.
// ---------------------------------------------------------------
#define PIN_OPTO_CW     3     // Yaesu pin 4–5 polarity A  (RIGHT / CW)
#define PIN_OPTO_CCW    2     // Yaesu pin 4–5 polarity B  (LEFT  / CCW)
#define PIN_LED         8     // onboard LED, active LOW on SuperMini
