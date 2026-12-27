// Dexcom Share: logs in as the sensor wearer's Dexcom account and reads the recent readings (no boluses, carbs or
// IOB: Dexcom Share has none). From GlucoCube's DexcomClient. Results use the same codes as the Gluroo client, so
// the feed and the screen treat both alike; BadToken here means Dexcom refused the username or password.
#pragma once

#include <Arduino.h>

#include "Glucose.h"
#include "Gluroo.h"

namespace dexcom {

// Dexcom Share keeps 24 hours, at most 288 readings.
constexpr int MAX_MINUTES = 1440;
constexpr int MAX_COUNT = 288;

// Up to `maxCount` readings from the last `minutes`, added to `out`. Logs in (again, once a session expires) as
// needed. Never logs in after a refused password until the settings change: Dexcom locks accounts after a few.
gluroo::Result fetch(const String& user, const String& password, bool outsideUs, int minutes, int maxCount,
                     ReadingBuffer& out);
void reset();  // forget the session (the account changed)
const char* describe(gluroo::Result r);
int lastHttpStatus();

}  // namespace dexcom
