#include "Dexcom.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>

#include "DexcomCAs.h"
#include "DexcomParse.h"

namespace dexcom {
namespace {

// The public application ID used by Dexcom's own Share apps and by open-source Share clients.
constexpr const char* APPLICATION_ID = "d89443d2-327c-4a6f-89e5-496bbb0317db";

char sessionId[40] = "";
int httpStatus = 0;

struct Response {
    int status = -1;
    String body;
};

// POSTs to https://<host>/ShareWebServices/Services/<path>, checking the server against the Google Trust
// Services roots Dexcom's certificates chain to. TLS buffers are in PSRAM (see tlsCalloc in main.cpp).
Response post(bool outsideUs, const String& path, const String& json) {
    Response res;
    const String url = String("https://") + (outsideUs ? "shareous1.dexcom.com" : "share2.dexcom.com") +
                       "/ShareWebServices/Services/" + path;
    WiFiClientSecure client;
    client.setCACert(DEXCOM_ROOT_CAS);
    client.setHandshakeTimeout(15);
    HTTPClient http;
    http.setTimeout(15000);
    http.setReuse(false);
    if (!http.begin(client, url)) return res;
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Accept", "application/json");
    http.setUserAgent("GrokBot/" GROKBOT_VERSION);
    res.status = http.POST(json);
    if (res.status > 0) res.body = http.getString();
    httpStatus = res.status;
    http.end();
    return res;
}

String quoted(const String& s) {
    JsonDocument doc;
    doc.set(s);
    String out;
    serializeJson(doc, out);
    return out;
}

gluroo::Result classify(const Response& r) {
    if (r.status <= 0) return gluroo::Result::NetworkError;
    return parseError(r.body.c_str()) == ErrorKind::BadCredentials ? gluroo::Result::BadToken
                                                                    : gluroo::Result::ServerError;
}

// Two steps, as in Dexcom's own apps: account name -> account ID, then account ID -> session ID.
gluroo::Result login(const String& user, const String& password, bool outsideUs) {
    sessionId[0] = '\0';
    char accountId[40];
    Response r = post(outsideUs, "General/AuthenticatePublisherAccount",
                      String("{\"accountName\":") + quoted(user) + ",\"password\":" + quoted(password) +
                          ",\"applicationId\":\"" + APPLICATION_ID + "\"}");
    if (r.status != 200) return classify(r);
    if (!parseId(r.body.c_str(), accountId, sizeof accountId)) return gluroo::Result::BadToken;
    r = post(outsideUs, "General/LoginPublisherAccountById",
             String("{\"accountId\":\"") + accountId + "\",\"password\":" + quoted(password) +
                 ",\"applicationId\":\"" + APPLICATION_ID + "\"}");
    if (r.status != 200) return classify(r);
    if (!parseId(r.body.c_str(), sessionId, sizeof sessionId)) return gluroo::Result::BadToken;
    return gluroo::Result::Ok;
}

gluroo::Result read(bool outsideUs, int minutes, int maxCount, ReadingBuffer& out, bool& expired) {
    expired = false;
    const String path = String("Publisher/ReadPublisherLatestGlucoseValues?sessionId=") + sessionId +
                        "&minutes=" + minutes + "&maxCount=" + maxCount;
    Response r = post(outsideUs, path, "");
    if (r.status == 200) {
        const int64_t t = (int64_t)time(nullptr);
        const int n = parseReadings(r.body.c_str(), out, t > 1700000000 ? t : 0);
        Serial.printf("[dexcom] %d readings, %u bytes\n", n, (unsigned)r.body.length());
        return n >= 0 ? gluroo::Result::Ok : gluroo::Result::ServerError;
    }
    if (r.status > 0 && parseError(r.body.c_str()) == ErrorKind::SessionExpired) {
        expired = true;
        return gluroo::Result::ServerError;
    }
    return classify(r);
}

}  // namespace

gluroo::Result fetch(const String& user, const String& password, bool outsideUs, int minutes, int maxCount,
                     ReadingBuffer& out) {
    if (user.isEmpty() || password.isEmpty()) return gluroo::Result::BadToken;
    minutes = constrain(minutes, 5, MAX_MINUTES);
    maxCount = constrain(maxCount, 1, MAX_COUNT);
    if (sessionId[0] == '\0') {
        const gluroo::Result l = login(user, password, outsideUs);
        if (l != gluroo::Result::Ok) return l;
    }
    bool expired = false;
    gluroo::Result r = read(outsideUs, minutes, maxCount, out, expired);
    if (expired) {  // sessions last a few hours: log in again once and retry
        const gluroo::Result l = login(user, password, outsideUs);
        if (l != gluroo::Result::Ok) return l;
        r = read(outsideUs, minutes, maxCount, out, expired);
    }
    return r;
}

void reset() { sessionId[0] = '\0'; }

int lastHttpStatus() { return httpStatus; }

const char* describe(gluroo::Result r) {
    switch (r) {
        case gluroo::Result::Ok:
            return "connected";
        case gluroo::Result::BadToken:
            return "Dexcom refused the login";
        case gluroo::Result::NetworkError:
            return "cannot reach Dexcom";
        default:
            return "unexpected answer from Dexcom";
    }
}

}  // namespace dexcom
