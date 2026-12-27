// Parses Nightscout API v1 responses (also served by Gluroo Global Connect). Shared by the firmware and
// the host tests: only ArduinoJson, no network code.
#pragma once

#include <ArduinoJson.h>

#include "Basal.h"
#include "Glucose.h"
#include "Treatments.h"

namespace nightscout {

// Nightscout spells two trends differently from Dexcom Share.
inline Trend trendFromDirection(const char* d) {
    if (d == nullptr) return Trend::None;
    if (strcmp(d, "NOT COMPUTABLE") == 0) return Trend::NotComputable;
    if (strcmp(d, "RATE OUT OF RANGE") == 0) return Trend::RateOutOfRange;
    return trendFromName(d);
}

// A pasted site address can carry its token: https://site/?token=abc. The token moves to the token setting, which
// the settings page never shows, and the address is kept without its query. From GlucoCube.
inline size_t urlLengthWithoutQuery(const char* url) { return strcspn(url, "?#"); }

// Copies the token in the address's query to `out`, cut to fit; "" when there is none.
inline void tokenFromUrl(const char* url, char* out, size_t len) {
    out[0] = '\0';
    for (const char* p = url + strcspn(url, "?#"); *p == '?' || *p == '&'; p += strcspn(p, "&#")) {
        p++;
        if (strncmp(p, "token=", 6) != 0) continue;
        p += 6;
        size_t n = strcspn(p, "&#");
        if (n >= len) n = len - 1;
        memcpy(out, p, n);
        out[n] = '\0';
        return;
    }
}

// Keeps only the fields we use, so a long response fits in the ESP8266's heap.
inline void entriesFilter(JsonDocument& f) {
    f[0]["sgv"] = true;
    f[0]["date"] = true;
    f[0]["direction"] = true;
    f[0]["trend"] = true;
}

inline void treatmentsFilter(JsonDocument& f) {
    f[0]["created_at"] = true;
    f[0]["mills"] = true;
    f[0]["date"] = true;
    f[0]["insulin"] = true;
    f[0]["carbs"] = true;
    f[0]["notes"] = true;
    f[0]["foodType"] = true;
    f[0]["eventType"] = true;
    f[0]["automatic"] = true;
    f[0]["absolute"] = true;
    f[0]["rate"] = true;
    f[0]["duration"] = true;
}

// /api/v1/entries/sgv.json -> readings. Returns how many were read, or -1 if it is not an array. With `now` (UTC
// seconds) set, readings stamped in the future are left out.
inline int readEntries(JsonDocument& doc, ReadingBuffer& out, int64_t now = 0) {
    JsonArray arr = doc.as<JsonArray>();
    if (arr.isNull()) return -1;
    int n = 0;
    for (JsonObject e : arr) {
        const int sgv = e["sgv"] | 0;
        const int64_t ms = e["date"] | (int64_t)0;
        if (sgv <= 0 || ms < 1000000000000LL || fromTheFuture(ms / 1000, now)) continue;
        Reading r;
        r.epoch = ms / 1000;
        r.mgdl = (int16_t)(sgv > 401 ? 401 : sgv);
        r.trend = e["direction"].is<const char*>() ? trendFromDirection(e["direction"]) : trendFromNumber(e["trend"] | 0);
        out.add(r);
        n++;
    }
    return n;
}

inline int64_t treatmentTime(JsonObject t) {
    const int64_t ms = t["mills"] | (int64_t)0;
    if (ms > 1000000000000LL) return ms / 1000;
    const int64_t d = t["date"] | (int64_t)0;
    if (d > 1000000000000LL) return d / 1000;
    return parseIsoTime(t["created_at"] | "");
}

// /api/v1/treatments.json -> boluses and carbs. Returns how many were kept, or -1 if not an array.
inline int readTreatments(JsonDocument& doc, TreatmentBuffer& out) {
    JsonArray arr = doc.as<JsonArray>();
    if (arr.isNull()) return -1;
    int n = 0;
    for (JsonObject j : arr) {
        Treatment t;
        t.epoch = treatmentTime(j);
        if (t.epoch == 0) continue;
        const float u = j["insulin"] | 0.0f;
        const float g = j["carbs"] | 0.0f;
        if (u > 0 && u < 100) t.insulinCenti = (uint16_t)lroundf(u * 100);
        if (g > 0 && g < 1000) t.carbs = (uint16_t)lroundf(g);
        if (t.insulinCenti == 0 && t.carbs == 0) continue;
        const char* ev = j["eventType"] | "";
        t.automatic = (j["automatic"] | false) || strstr(ev, "Automatic") != nullptr || strstr(ev, "SMB") != nullptr;
        if (t.carbs) {
            const char* food = j["foodType"] | "";
            shortTag(*food ? food : (j["notes"] | ""), t.tag, sizeof t.tag);
        }
        out.add(t);
        n++;
    }
    return n;
}

// "Temp Basal" treatments -> delivered basal rates. Returns how many were read, or -1 if not an array.
inline int readBasals(JsonDocument& doc, BasalBuffer& out) {
    JsonArray arr = doc.as<JsonArray>();
    if (arr.isNull()) return -1;
    int n = 0;
    for (JsonObject j : arr) {
        const char* ev = j["eventType"] | "";
        if (strcmp(ev, "Temp Basal") != 0) continue;
        BasalRate b;
        b.epoch = treatmentTime(j);
        const float rate = j["absolute"].is<float>() ? (j["absolute"] | 0.0f) : (j["rate"] | -1.0f);
        if (b.epoch == 0 || rate < 0 || rate > 50) continue;
        b.centi = (uint16_t)lroundf(rate * 100);
        const float dur = j["duration"] | 0.0f;  // minutes
        b.durationMin = dur > 0 && dur < 24 * 60 ? (uint16_t)lroundf(dur) : 0;
        out.add(b);
        n++;
    }
    return n;
}

}  // namespace nightscout
