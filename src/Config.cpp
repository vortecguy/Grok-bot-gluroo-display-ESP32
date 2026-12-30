#include "Config.h"

#include <algorithm>

#include <Preferences.h>
#include <mbedtls/sha256.h>
#include <nvs.h>

#include "NightscoutParse.h"

Config config;

namespace {
constexpr const char* NS = "grokbot";
constexpr const char* GLUROO_NS = "gluroo";  // where gluroo-display kept its settings

// The glucose settings. Key names as gluroo-display used them; none clash with Grok's.
void loadGlucose(Config& c, Preferences& p) {
    c.url = p.getString("url", c.url);
    c.token = p.getString("token", c.token);
    if (p.isKey("dexuser")) c.dexUser = p.getString("dexuser", c.dexUser);
    if (p.isKey("dexpw")) c.dexPass = p.getString("dexpw", c.dexPass);
    c.dexOutsideUs = p.getBool("dexous", c.dexOutsideUs);
    // Before there was a choice, a URL meant Gluroo.
    c.source = p.isKey("gsrc") ? (GlucoseSource)std::min<uint8_t>(p.getUChar("gsrc", 0), 2)
               : c.url.length()  ? GlucoseSource::Nightscout
                                 : GlucoseSource::Off;
    c.units = p.getUChar("units", 0) ? Units::MmolL : Units::MgDl;
    c.limits.urgentLow = p.getShort("ulow", c.limits.urgentLow);
    c.limits.low = p.getShort("low", c.limits.low);
    c.limits.high = p.getShort("high", c.limits.high);
    c.limits.urgentHigh = p.getShort("uhigh", c.limits.urgentHigh);
    c.nightBrightness = p.getUChar("nbright", c.nightBrightness);
    c.nightStart = p.getUChar("nstart", c.nightStart);
    c.nightEnd = p.getUChar("nend", c.nightEnd);
    c.treatments = p.getBool("treat", c.treatments);
    c.grokSeesGlucose = p.getBool("grokglu", c.grokSeesGlucose);
    c.iobMinutes = p.getUShort("iob", c.iobMinutes);
    c.carbMinutes = p.getUShort("cabs", c.carbMinutes);
    c.isf = p.getUShort("isf", c.isf);
    c.carbRatio = p.getUShort("cr", c.carbRatio);
    c.staleMinutes = p.getUChar("stale", c.staleMinutes);
    c.carbPeakMin = p.getUShort("cpeak", c.carbPeakMin);
    c.insulinDiaMin = p.getUShort("idia", c.insulinDiaMin);
    c.insulinPeakMin = p.getUShort("ipeak", c.insulinPeakMin);
    c.basalSchedule = p.getString("sched", c.basalSchedule);
    c.futureStrip = p.getBool("future", c.futureStrip);
    c.forecast = p.getBool("forecast", c.forecast);
    c.view = p.getUChar("view", c.view);
    c.graphHours = p.getUChar("ghours", c.graphHours);
    if (c.graphHours != 6 && c.graphHours != 12 && c.graphHours != 24) c.graphHours = 6;
    c.showCarbs = p.getBool("scarb", c.showCarbs);
    c.showInsulin = p.getBool("sins", c.showInsulin);
    c.historyIdleSec = p.getUShort("histidle", c.historyIdleSec);
}

void saveGlucose(const Config& c, Preferences& p) {
    p.putString("url", c.url);
    p.putString("token", c.token);
    p.putUChar("gsrc", (uint8_t)c.source);
    p.putString("dexuser", c.dexUser);
    p.putString("dexpw", c.dexPass);
    p.putBool("dexous", c.dexOutsideUs);
    p.putUChar("units", c.units == Units::MmolL ? 1 : 0);
    p.putShort("ulow", c.limits.urgentLow);
    p.putShort("low", c.limits.low);
    p.putShort("high", c.limits.high);
    p.putShort("uhigh", c.limits.urgentHigh);
    p.putUChar("nbright", c.nightBrightness);
    p.putUChar("nstart", c.nightStart);
    p.putUChar("nend", c.nightEnd);
    p.putBool("treat", c.treatments);
    p.putBool("grokglu", c.grokSeesGlucose);
    p.putUShort("iob", c.iobMinutes);
    p.putUShort("cabs", c.carbMinutes);
    p.putUShort("isf", c.isf);
    p.putUShort("cr", c.carbRatio);
    p.putUChar("stale", c.staleMinutes);
    p.putUShort("cpeak", c.carbPeakMin);
    p.putUShort("idia", c.insulinDiaMin);
    p.putUShort("ipeak", c.insulinPeakMin);
    p.putString("sched", c.basalSchedule);
    p.putBool("future", c.futureStrip);
    p.putBool("forecast", c.forecast);
    p.putUChar("view", c.view);
    p.putUChar("ghours", c.graphHours);
    p.putBool("scarb", c.showCarbs);
    p.putBool("sins", c.showInsulin);
    p.putUShort("histidle", c.historyIdleSec);
}
}  // namespace

void Config::load() {
    Preferences p;
    p.begin(NS, true);
    if (p.isKey("key")) apiKey = p.getString("key", apiKey);
    if (p.isKey("name")) agentName = p.getString("name", agentName);
    if (p.isKey("voice")) voice = p.getString("voice", voice);
    if (p.isKey("persona")) persona = p.getString("persona", persona);
    if (p.isKey("loc")) location = p.getString("loc", location);
    if (p.isKey("tz")) timezone = p.getString("tz", timezone);
    if (p.isKey("cal")) calendarUrl = p.getString("cal", calendarUrl);
    if (p.isKey("haurl")) haUrl = p.getString("haurl", haUrl);
    if (p.isKey("hatok")) haToken = p.getString("hatok", haToken);
    if (p.isKey("devname")) deviceName = p.getString("devname", deviceName);
    if (p.isKey("house")) houseCode = p.getString("house", houseCode);
    allowDropIn = p.getBool("dropin", allowDropIn);
    if (p.isKey("musurl")) musicUrl = p.getString("musurl", musicUrl);
    if (p.isKey("mustok")) musicToken = p.getString("mustok", musicToken);
    meetingLeadMin = p.getUChar("lead", meetingLeadMin);
    use24h = p.getBool("h24", use24h);
    volume = p.getUChar("vol", volume);
    brightness = p.getUChar("bright", brightness);
    // "follow2": the default went from 8 to 16 s, so a stored 8 under the old key is not carried over.
    followUpSec = p.getUChar("follow2", followUpSec);
    muted = p.getBool("muted", muted);
    wakeWord = p.getBool("wake", wakeWord);
    chimes = p.getBool("chimes", chimes);
    captions = p.getBool("captions", captions);
    // "search2": the default went from off to on, so an off saved under the old key is not carried over.
    webSearch = p.getBool("search2", webSearch);
    flip = p.getBool("flip", flip);
    const bool haveGlucose = p.isKey("url");
    if (haveGlucose) loadGlucose(*this, p);
    p.end();
    if (!haveGlucose) {
        // A unit that ran gluroo-display before: take its glucose settings once (saved here on the next save).
        nvs_handle_t h;  // asked quietly first: Preferences logs an error when the namespace doesn't exist
        if (nvs_open(GLUROO_NS, NVS_READONLY, &h) == ESP_OK) {
            nvs_close(h);
            Preferences old;
            if (old.begin(GLUROO_NS, true)) {
                if (old.isKey("url")) loadGlucose(*this, old);
                old.end();
            }
        }
    }
    if (agentName.length() == 0) agentName = "Grok";
    if (voice.length() == 0) voice = "ara";
    {
        Preferences t;
        t.begin(NS, true);
        grokOn = t.getBool("grokon", true);
        calendarOn = t.isKey("calon") ? t.getBool("calon", false) : calendarUrl.length() > 0;
        homeOn = t.isKey("haon") ? t.getBool("haon", false) : haUrl.length() > 0;
        intercomOn = t.isKey("icon") ? t.getBool("icon", false) : houseCode.length() > 0;
        musicOn = t.isKey("muson") ? t.getBool("muson", false) : musicUrl.length() > 0;
        t.end();
    }
    {
        Preferences a;
        a.begin(NS, true);
        if (a.isKey("admin")) adminHash = a.getString("admin", "");
        a.end();
    }
    // A token pasted as part of the address (https://site/?token=...) moves to the token setting: the address is
    // shown on the settings page, a token never is.
    const size_t bare = nightscout::urlLengthWithoutQuery(url.c_str());
    if (bare < url.length()) {
        char fromUrl[200];
        nightscout::tokenFromUrl(url.c_str(), fromUrl, sizeof fromUrl);
        if (token.isEmpty()) token = fromUrl;
        url.remove(bare);
        save();
    }
}

namespace {
// Salted with this chip's MAC, so the same password gives a different hash on each device.
String passwordHash(const String& password) {
    const uint64_t mac = ESP.getEfuseMac();
    mbedtls_sha256_context ctx;
    uint8_t d[32];
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts_ret(&ctx, 0);
    mbedtls_sha256_update_ret(&ctx, (const uint8_t*)"grokbot-settings:", 17);
    mbedtls_sha256_update_ret(&ctx, (const uint8_t*)&mac, sizeof mac);
    mbedtls_sha256_update_ret(&ctx, (const uint8_t*)password.c_str(), password.length());
    mbedtls_sha256_finish_ret(&ctx, d);
    mbedtls_sha256_free(&ctx);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    return String(hex);
}
}  // namespace

void Config::setAdminPassword(const String& password) {
    adminHash = password.length() ? passwordHash(password) : String();
    Preferences p;
    p.begin(NS, false);
    if (adminHash.length()) p.putString("admin", adminHash);
    else if (p.isKey("admin")) p.remove("admin");
    p.end();
}

bool Config::adminPasswordIs(const String& password) const {
    if (adminHash.isEmpty()) return true;
    const String h = passwordHash(password);
    uint8_t diff = 0;  // compared in full, whatever the first difference
    for (size_t i = 0; i < 64; i++) diff |= (uint8_t)(h[i] ^ adminHash[i]);
    return diff == 0 && adminHash.length() == 64;
}

void Config::save() const {
    Preferences p;
    p.begin(NS, false);
    p.putString("key", apiKey);
    p.putString("name", agentName);
    p.putString("voice", voice);
    p.putString("persona", persona);
    p.putString("loc", location);
    p.putString("tz", timezone);
    p.putBool("h24", use24h);
    p.putUChar("vol", volume);
    p.putUChar("bright", brightness);
    p.putUChar("follow2", followUpSec);
    p.putBool("muted", muted);
    p.putBool("wake", wakeWord);
    p.putBool("chimes", chimes);
    p.putBool("captions", captions);
    p.putBool("search2", webSearch);
    p.putBool("flip", flip);
    p.putString("cal", calendarUrl);
    // The direct Tuya connection is gone (Home Assistant replaces it): drop its keys, the secret included.
    for (const char* k : {"tuyadc", "tuyaid", "tuyasec"})
        if (p.isKey(k)) p.remove(k);
    p.putString("haurl", haUrl);
    p.putString("hatok", haToken);
    p.putUChar("lead", meetingLeadMin);
    p.putString("devname", deviceName);
    p.putString("house", houseCode);
    p.putBool("dropin", allowDropIn);
    p.putBool("grokon", grokOn);
    p.putBool("calon", calendarOn);
    p.putBool("haon", homeOn);
    p.putBool("icon", intercomOn);
    p.putBool("muson", musicOn);
    p.putString("musurl", musicUrl);
    p.putString("mustok", musicToken);
    saveGlucose(*this, p);
    p.end();
}
