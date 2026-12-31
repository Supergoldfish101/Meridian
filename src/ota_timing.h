#pragma once
#include <stdint.h>

// Signed-age semantics without signed overflow: future timestamps are not expired.
// Upload inactivity is bounded to two minutes, far below half the millis() period.
constexpr bool otaTimeoutExpired(uint32_t now, uint32_t lastActivity) {
  return uint32_t(now - lastActivity) > 120000U &&
         uint32_t(now - lastActivity) < 0x80000000U;
}

// Regression: a chunk arriving after the loop timestamp must not abort the upload.
static_assert(!otaTimeoutExpired(1000U, 1001U), "fresh upload chunk is not a timeout");
static_assert(!otaTimeoutExpired(121000U, 1000U), "timeout boundary is exclusive");
static_assert(otaTimeoutExpired(121001U, 1000U), "inactive upload must time out");
static_assert(!otaTimeoutExpired(5U, 0xfffffff0U), "recent activity across millis wrap");
static_assert(otaTimeoutExpired(120000U, 0xffffff00U), "timeout across millis wrap");
