// Gluroo Global Connect (Nightscout API v1): glucose entries, boluses and carbs over HTTPS.
#pragma once

#include <Arduino.h>

#include "Basal.h"
#include "Config.h"
#include "Glucose.h"
#include "Treatments.h"

namespace gluroo {

enum class Result : uint8_t { Ok, BadToken, NetworkError, ServerError };

// The latest `count` readings, or with fromEpoch/toEpoch set those in [from, to).
Result fetchEntries(const Config& c, int count, ReadingBuffer& out, int64_t fromEpoch = 0, int64_t toEpoch = 0);
// Boluses and carbs into `out`, delivered basal rates into `basals` (one request), from `sinceEpoch`
// up to `untilEpoch` (0 = now).
Result fetchTreatments(const Config& c, int64_t sinceEpoch, TreatmentBuffer& out, BasalBuffer& basals, int64_t untilEpoch = 0);
// Gluroo's own insulin and carbs on board (devicestatus glurooIob / glurooCob): units x 100 and grams,
// NO_VALUE when the answer has none. IOB can be negative (basal withheld).
constexpr int NO_VALUE = -99999;
Result fetchOnBoard(const Config& c, int& iobCenti, int& cobGrams);
const char* describe(Result r);
int lastHttpStatus();

}  // namespace gluroo
