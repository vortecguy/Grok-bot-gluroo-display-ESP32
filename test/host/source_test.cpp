// Host test for the glucose sources and the page guard: make -C test/host sources
// Dexcom Share and Nightscout parsing, readings from the future, a token pasted in the address, and the checks
// that tell this device's own pages apart from other sites. Made-up values only.
#include <cstdio>

#include "DexcomParse.h"
#include "NightscoutParse.h"
#include "WebGuard.h"

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #c);             \
            failures++;                                             \
        }                                                           \
    } while (0)

static const int64_t NOW = 1795430000;

static void dexcomReadings() {
    char body[512];
    snprintf(body, sizeof body,
             "[{\"WT\":\"Date(%lld000)\",\"ST\":\"x\",\"Value\":123,\"Trend\":\"Flat\"},"
             "{\"WT\":\"Date(%lld000-0500)\",\"Value\":118,\"Trend\":4},"
             "{\"WT\":\"Date(%lld000)\",\"Value\":140,\"Trend\":\"SingleUp\"},"
             "{\"WT\":\"bad\",\"Value\":100,\"Trend\":\"Flat\"}]",
             (long long)(NOW - 60), (long long)(NOW - 360), (long long)(NOW + 3600));
    ReadingBuffer rb;
    CHECK(dexcom::parseReadings(body, rb, NOW) == 2);  // the future one and the malformed one are left out
    CHECK(rb.size() == 2);
    CHECK(rb.latest().mgdl == 123 && rb.latest().trend == Trend::Flat);
    CHECK(rb[0].mgdl == 118 && rb[0].trend == Trend::Flat);
    CHECK(dexcom::parseReadings("{\"Code\":\"x\"}", rb) == -1);
}

static void dexcomLogin() {
    char id[40];
    CHECK(dexcom::parseId("\"1a2b3c4d-0000-4000-8000-0123456789ab\"", id, sizeof id));
    CHECK(!dexcom::parseId("\"00000000-0000-0000-0000-000000000000\"", id, sizeof id));
    CHECK(!dexcom::parseId("{\"Code\":\"AccountPasswordInvalid\"}", id, sizeof id));
    CHECK(dexcom::parseError("{\"Code\":\"AccountPasswordInvalid\"}") == dexcom::ErrorKind::BadCredentials);
    CHECK(dexcom::parseError("{\"Code\":\"SSO_AuthenticateAccountNotFound\"}") == dexcom::ErrorKind::BadCredentials);
    CHECK(dexcom::parseError("{\"Code\":\"SessionIdNotFound\"}") == dexcom::ErrorKind::SessionExpired);
    CHECK(dexcom::parseError("<html>") == dexcom::ErrorKind::Other);
}

static void nightscoutFuture() {
    char body[256];
    snprintf(body, sizeof body, "[{\"sgv\":150,\"date\":%lld000,\"direction\":\"Flat\"},{\"sgv\":99,\"date\":%lld000}]",
             (long long)(NOW - 120), (long long)(NOW + 7200));
    JsonDocument doc;
    deserializeJson(doc, body);
    ReadingBuffer rb;
    CHECK(nightscout::readEntries(doc, rb, NOW) == 1);
    CHECK(rb.size() == 1 && rb.latest().mgdl == 150);
    ReadingBuffer noClock;
    CHECK(nightscout::readEntries(doc, noClock) == 2);  // without the time, nothing to compare against
}

static void tokenInUrl() {
    char t[32];
    const char* url = "https://abc123.ns.example.com/?token=reader-1a2b3c&x=1";
    nightscout::tokenFromUrl(url, t, sizeof t);
    CHECK(strcmp(t, "reader-1a2b3c") == 0);
    CHECK(nightscout::urlLengthWithoutQuery(url) == strlen("https://abc123.ns.example.com/"));
    nightscout::tokenFromUrl("https://abc123.ns.example.com", t, sizeof t);
    CHECK(t[0] == '\0');
    nightscout::tokenFromUrl("https://a.example.com/?x=1&token=zz#frag", t, sizeof t);
    CHECK(strcmp(t, "zz") == 0);
    char small[4];
    nightscout::tokenFromUrl("https://a/?token=abcdef", small, sizeof small);
    CHECK(strcmp(small, "abc") == 0);
}

static void guard() {
    using namespace webguard;
    CHECK(hostIsDevice("10.0.0.20", "10.0.0.20", "grokbot-kitchen"));
    CHECK(hostIsDevice("10.0.0.20:80", "10.0.0.20", "grokbot-kitchen"));
    CHECK(!hostIsDevice("10.0.0.20:8080", "10.0.0.20", "grokbot-kitchen"));
    CHECK(hostIsDevice("grokbot-kitchen.local", "10.0.0.20", "grokbot-kitchen"));
    CHECK(hostIsDevice("GrokBot-Kitchen.home.arpa", "10.0.0.20", "grokbot-kitchen"));
    CHECK(!hostIsDevice("grokbot-kitchen.attacker.example", "10.0.0.20", "grokbot-kitchen"));
    CHECK(!hostIsDevice("grokbot-kitchenx.local", "10.0.0.20", "grokbot-kitchen"));
    CHECK(!hostIsDevice("", "10.0.0.20", "grokbot-kitchen"));
    CHECK(hostIsDevice("grokbot.local", "10.0.0.20", "grokbot"));
    CHECK(originIsOwnPage("", "10.0.0.20"));
    CHECK(originIsOwnPage("http://10.0.0.20", "10.0.0.20"));
    CHECK(originIsOwnPage("http://grokbot-kitchen.local", "grokbot-kitchen.local"));
    CHECK(!originIsOwnPage("https://attacker.example", "10.0.0.20"));
    CHECK(!originIsOwnPage("null", "10.0.0.20"));
    CHECK(plainText("correct horse", ADMIN_PASSWORD_MIN, ADMIN_PASSWORD_MAX));
    CHECK(!plainText("short", ADMIN_PASSWORD_MIN, ADMIN_PASSWORD_MAX));
    CHECK(!plainText("tab\there-x", ADMIN_PASSWORD_MIN, ADMIN_PASSWORD_MAX));
    CHECK(wrongPasswordWaitMs(0) == 0 && wrongPasswordWaitMs(3) == 2000 && wrongPasswordWaitMs(4) == 4000);
    CHECK(wrongPasswordWaitMs(100) == 64000);
}

int main() {
    dexcomReadings();
    dexcomLogin();
    nightscoutFuture();
    tokenInUrl();
    guard();
    if (failures) {
        printf("%d failed\n", failures);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
