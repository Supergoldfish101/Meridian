#pragma once

#include <math.h>

// The stock G-450ADC exposes a two-wire 0..500 ohm rheostat.  With the
// documented 470 ohm excitation resistor the ADC voltage is not linear in shaft
// position.  `rawFraction` is the endpoint-normalized ADC reading; this
// converts it back to normalized resistance/travel. Default k = 470 / 500 = 0.94.
// The saved curve ratio can be tuned against known intermediate headings.
inline bool feedbackCurveRatioValid(float k) {
  return isfinite(k) && k >= 0.1f && k <= 10.0f;
}
inline float feedbackTravelFraction(float rawFraction, bool twoWireRheostat, float k = 0.94f) {
  if (!twoWireRheostat) return rawFraction;
  if (!feedbackCurveRatioValid(k)) k = 0.94f;
  const float den = k + 1.0f - rawFraction;
  if (fabsf(den) < 0.001f) return rawFraction < 0 ? -10.0f : 10.0f;
  return (k * rawFraction) / den;
}

inline bool calibrationSpanValid(int adcCcw, int adcCw) {
  int span = adcCw - adcCcw;
  if (span < 0) span = -span;
  return adcCcw >= 0 && adcCcw <= 4095 && adcCw >= 0 && adcCw <= 4095 &&
         span >= 100;
}
