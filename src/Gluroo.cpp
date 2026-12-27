#include <esp_heap_caps.h>
#include <algorithm>
#include "Gluroo.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/sha1.h>
#include <time.h>

#include "NightscoutParse.h"
#include "NightscoutCAs.h"

namespace gluroo {
namespace {

int httpStatus = 0;

// A day of readings parses to ~100 KB: keep JSON documents in PSRAM, off the internal heap TLS needs.
struct PsramAllocator : ArduinoJson::Allocator {
    void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
    void deallocate(void* p) override { heap_caps_free(p); }
    void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
PsramAllocator psram;

String isoTime(int64_t epoch) {
    char out[24];
    time_t t = (time_t)epoch;
    struct tm g;
    gmtime_r(&t, &g);
    strftime(out, sizeof out, "%Y-%m-%dT%H:%M:%SZ", &g);
    return String(out);
}

// "https://abc.ns.gluroo.com/?token=x" -> "https://abc.ns.gluroo.com"
String baseUrl(const Config& c) {
    String u = c.url;
    u.trim();
    const int q = u.indexOf('?');
    if (q >= 0) u = u.substring(0, q);
    while (u.endsWith("/")) u.remove(u.length() - 1);
    if (!u.startsWith("http://") && !u.startsWith("https://")) u = String("https://") + u;
    return u;
}

String token(const Config& c) {
    String t = c.token;
    t.trim();
    if (t.length() == 0) {
        const int q = c.url.indexOf("token=");
        if (q >= 0) {
            t = c.url.substring(q + 6);
            const int amp = t.indexOf('&');
            if (amp >= 0) t = t.substring(0, amp);
            t.trim();
        }
    }
    return t;
}

String sha1Hex(const String& s) {
    uint8_t d[20];
    mbedtls_sha1_ret((const unsigned char*)s.c_str(), s.length(), d);
    char hex[41];
    for (int i = 0; i < 20; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    return String(hex);
}

// Reads the whole answer into PSRAM, then parses it. Parsing straight from a TLS stream failed: the stream's
// read timeout is 1 s whatever the socket's is, Gluroo's answers can pause longer than that between TLS
// records, and the wait is a busy loop that starved the idle task. Here a pause sleeps, up to 15 s.
Result readBody(HTTPClient& http, const String& path, JsonDocument& filter, JsonDocument& doc) {
    constexpr size_t MAX_BODY = 1024 * 1024;
    constexpr uint32_t STALL_MS = 15000;
    const int length = http.getSize();  // -1 when the server doesn't say: read until it closes
    const size_t cap = length > 0 ? std::min((size_t)length, MAX_BODY) : MAX_BODY;
    uint8_t* buf = (uint8_t*)heap_caps_malloc(cap + 1, MALLOC_CAP_SPIRAM);
    if (!buf) return Result::ServerError;
    WiFiClient* s = http.getStreamPtr();
    size_t got = 0;
    const uint32_t start = millis();
    uint32_t last = start, longest = 0;
    while (s && got < cap) {
        const int a = s->available();
        if (a > 0) {
            const int n = s->read(buf + got, std::min((size_t)a, cap - got));
            if (n > 0) {
                longest = std::max<uint32_t>(longest, millis() - last);
                last = millis();
                got += n;
                continue;
            }
        }
        if (!s->connected()) break;
        if (millis() - last > STALL_MS) break;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    const String name = path.substring(0, path.indexOf('?'));
    Result r = Result::Ok;
    if (length > 0 && got < (size_t)length) {
        Serial.printf("[gluroo] %s: %u of %d bytes, then nothing for %u ms\n", name.c_str(), (unsigned)got, length,
                      (unsigned)(millis() - last));
        r = Result::ServerError;
    } else {
        const DeserializationError e = deserializeJson(doc, (const char*)buf, got, DeserializationOption::Filter(filter));
        if (e) {  // says why, without the link, the token or any data
            Serial.printf("[gluroo] %s: %s after %u bytes\n", name.c_str(), e.c_str(), (unsigned)got);
            r = Result::ServerError;
        }
    }
    Serial.printf("[gluroo] %s: %u bytes in %u ms, longest pause %u ms\n", name.c_str(), (unsigned)got,
                  (unsigned)(millis() - start), (unsigned)longest);
    heap_caps_free(buf);
    return r;
}

// GETs `path` and parses the JSON array straight from the connection through `filter`.
Result getJson(const Config& c, const String& path, JsonDocument& filter, JsonDocument& doc) {
    httpStatus = 0;
    const String t = token(c);
    String url = baseUrl(c) + path;
    if (t.length()) url += String(path.indexOf('?') >= 0 ? "&" : "?") + "token=" + t;

    const bool tls = url.startsWith("https://");
    WiFiClientSecure secure;
    WiFiClient plain;
    if (tls) {
        secure.setCACert(NIGHTSCOUT_ROOT_CAS);
        secure.setTimeout(15);
    }
    HTTPClient http;
    http.setTimeout(15000);
    http.setReuse(false);
    http.useHTTP10(true);  // no chunked encoding, so the stream is plain JSON
    if (!(tls ? http.begin(secure, url) : http.begin(plain, url))) return Result::NetworkError;
    http.addHeader("Accept", "application/json");
    http.setUserAgent("GrokBot/" GROKBOT_VERSION);
    if (t.length()) http.addHeader("api-secret", sha1Hex(t));  // Nightscout API_SECRET style
    const int status = http.GET();
    httpStatus = status;
    Result r = Result::Ok;
    if (status <= 0) {
        r = Result::NetworkError;
    } else if (status == 401 || status == 403) {
        r = Result::BadToken;
    } else if (status != 200) {
        r = Result::ServerError;
    } else {
        r = readBody(http, path, filter, doc);
    }
    http.end();
    return r;
}

}  // namespace

Result fetchEntries(const Config& c, int count, ReadingBuffer& out, int64_t fromEpoch, int64_t toEpoch) {
    JsonDocument filter;
    nightscout::entriesFilter(filter);
    JsonDocument doc(&psram);
    String path = String("/api/v1/entries/sgv.json?count=") + count;
    if (toEpoch > 0) {  // milliseconds, as Nightscout's `date`
        path += String("&find[date][$gte]=") + String((double)fromEpoch * 1000.0, 0) + "&find[date][$lt]=" +
                String((double)toEpoch * 1000.0, 0);
    }
    const Result r = getJson(c, path, filter, doc);
    if (r != Result::Ok) return r;
    const int64_t now = (int64_t)time(nullptr);
    return nightscout::readEntries(doc, out, now > 1700000000 ? now : 0) < 0 ? Result::ServerError : Result::Ok;
}

Result fetchTreatments(const Config& c, int64_t sinceEpoch, TreatmentBuffer& out, BasalBuffer& basals, int64_t untilEpoch) {
    JsonDocument filter;
    nightscout::treatmentsFilter(filter);
    JsonDocument doc(&psram);
    String path = "/api/v1/treatments.json?count=1000&find[created_at][$gte]=" + isoTime(sinceEpoch);
    if (untilEpoch > 0) path += "&find[created_at][$lt]=" + isoTime(untilEpoch);
    const Result r = getJson(c, path, filter, doc);
    if (r != Result::Ok) return r;
    // On the heap (PSRAM): ~10 KB, far too much for the loop task's stack next to the TLS client.
    static TreatmentBuffer* fresh = new TreatmentBuffer;
    static BasalBuffer* freshBasals = new BasalBuffer;
    fresh->clear();
    freshBasals->clear();
    if (nightscout::readTreatments(doc, *fresh) < 0) return Result::ServerError;
    out = *fresh;  // the source is the record: a deleted treatment disappears here too
    nightscout::readBasals(doc, *freshBasals);
    basals = *freshBasals;
    return Result::Ok;
}

Result fetchOnBoard(const Config& c, int& iobCenti, int& cobGrams) {
    JsonDocument filter;
    filter[0]["glurooIob"] = true;
    filter[0]["glurooCob"] = true;
    filter[0]["openaps"]["iob"]["iob"] = true;
    JsonDocument doc;
    const Result r = getJson(c, "/api/v1/devicestatus.json?count=1", filter, doc);
    if (r != Result::Ok) return r;
    JsonObject d = doc[0];
    if (d.isNull()) return Result::ServerError;
    iobCenti = NO_VALUE;
    cobGrams = NO_VALUE;
    if (d["glurooIob"].is<float>()) {
        iobCenti = (int)lroundf(d["glurooIob"].as<float>() * 100);
    } else if (d["openaps"]["iob"]["iob"].is<float>()) {
        iobCenti = (int)lroundf(d["openaps"]["iob"]["iob"].as<float>() * 100);
    }
    if (d["glurooCob"].is<float>()) cobGrams = (int)lroundf(d["glurooCob"].as<float>());
    return Result::Ok;
}

const char* describe(Result r) {
    switch (r) {
        case Result::Ok:
            return "connected";
        case Result::BadToken:
            return "Gluroo rejected the token";
        case Result::NetworkError:
            return "cannot reach Gluroo";
        default:
            return "unexpected answer from Gluroo";
    }
}

int lastHttpStatus() { return httpStatus; }

}  // namespace gluroo
