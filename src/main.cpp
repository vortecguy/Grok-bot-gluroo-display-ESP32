// Grok Bot: a "Hey Grok" voice assistant on the Freenove FNK0104N (ESP32-S3, 3.5" 480x320 landscape).
//
// Start-up: no saved WiFi -> setup hotspot "GrokBot-xxxxxx" with a QR code to join it (WiFiManager). Once online,
// with no xAI API key saved, the screen shows a QR code for the device's own settings page, where the key is
// pasted ("sign in"). The settings stay at http://<ip>/ and http://grokbot-<name>.local/
// (also http://grokbot.local/ when no other device has it). Hold the screen 6 s to reopen
// the setup hotspot.
//
// Touch: the microphone (top left) mutes/unmutes. The agent starts a conversation without the wake word; while
// Grok is talking, a tap stops it and listens; holding the agent for a second hangs up.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <esp_heap_caps.h>

#include <new>
#include <mbedtls/base64.h>
#include <mbedtls/platform.h>
#include <mdns.h>
#include <time.h>

#include "Assistant.h"
#include "Audio.h"
#include "Background.h"
#include "Calendar.h"
#include "Config.h"
#include "Firmware.h"
#include "GlucoseFeed.h"
#include "GlucoseTools.h"
#include "GlucoseView.h"
#include "NetLock.h"
#include "Grok.h"
#include "Home.h"
#include "Intercom.h"
#include "Memory.h"
#include "Music.h"
#include "NightscoutParse.h"
#include "Panel.h"
#include "RootCAs.h"
#include "Touch.h"
#include "Ui.h"
#include "Voice.h"
#include "Wake.h"
#include "WebGuard.h"

// 16 KB for loop(): TLS for the key check and drawing share it.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

GFXcanvas16* frame = nullptr;
U8G2_FOR_ADAFRUIT_GFX u8;
WiFiManager wm;
String apName, apPass;
String hotspotId;   // six hex digits from the MAC address, as in the hotspot's name
String mdnsHost;    // the name this device answers to on the network, without ".local"
bool shortName = false;  // also answering to grokbot.local

bool portalByUser = false;  // the hotspot was opened on purpose (long press / no WiFi saved)
bool online = false;        // onConnected() has run for the current connection

enum class KeyState : uint8_t { Unknown, Ok, Rejected };
KeyState keyState = KeyState::Unknown;
bool keyCheckPending = false;

String notice;               // a short message in place of the status line
uint32_t noticeUntil = 0;
uint32_t lastHash = 0;
// Which screen: the glucose screen is home; Grok's takes over while it is busy, and HAND_BACK_MS after.
constexpr uint32_t HAND_BACK_MS = 2000;
uint32_t grokUntilMs = 0;    // Grok's screen stays up until then
uint32_t signInUntilMs = 0;  // the sign-in screen, asked for by tapping the microphone on the glucose screen
bool showingGlucose = false; // what is on the panel now
int appliedBrightness = -1;
uint32_t wakeUntilMs = 0;    // a touch lit the screen while the night brightness is 0
uint32_t lastFrameMs = 0;
bool forceFull = true;

// ---- Settings page ---------------------------------------------------------------------------------------------
// A section that can be turned off has a Yes/No "use it" choice (data-sec names the part it opens) and its settings
// in that part, closed with "No". What is saved there is kept while it is off.
WiFiManagerParameter pIntro("<h3>Grok</h3>");
WiFiManagerParameter pGrokOn("grokon", "Use Grok, the voice assistant", "", 1, "type='hidden' data-yn='1:Yes;0:No' data-sec='secGrok'");
WiFiManagerParameter pGrokOpen(
    "<div id='secGrok'><p><b>Sign in to Grok:</b> open <a href='https://console.x.ai' target='_blank'>console.x.ai</a>, go to "
    "<i>API Keys</i>, create a key and paste it below. It is kept on this device only and sent only to "
    "api.x.ai. Usage is billed to that xAI account.</p>");
WiFiManagerParameter pKey("key", "xAI API key", "", 160, "type='password' placeholder='leave blank to keep the saved key'");
WiFiManagerParameter pSignOut("signout", "Sign out (removes the saved key)", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pName("name", "Agent name (shown on the screen)", "", 24);
WiFiManagerParameter pVoice("voice", "Voice (ara, eve, rex, sal, leo, ...)", "", 16);
WiFiManagerParameter pPersona("persona", "Extra instructions for Grok (optional)", "", 300);
WiFiManagerParameter pFollow("follow", "Discussion mode: keep listening this many seconds after an answer (0 = off)", "", 2);
WiFiManagerParameter pWake("wake", "Listen for \"Hey Grok\" (heard on the device only)", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pChimes("chimes", "Tones when listening starts and ends", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pCaptions("captions", "Show what Grok says on the screen", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pSearch("search", "Let Grok search the web and X", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pScreenHead("<hr><h3>Clock, screen and sound</h3>");
WiFiManagerParameter pVol("vol", "Speaker volume % (Grok, and the BG read out when you tap the clock)", "", 3);
WiFiManagerParameter pBright("bright", "Brightness % (day)", "", 3);
WiFiManagerParameter pNight("nbright", "Brightness % at night (0 = off)", "", 3);
WiFiManagerParameter pNStart("nstart", "Night starts at hour (0-23)", "", 2);
WiFiManagerParameter pNEnd("nend", "Night ends at hour (same as start = no dimming)", "", 2);
WiFiManagerParameter pLocation("loc", "Your town and state or country, e.g. Dallas, Texas (for weather and local questions)", "", 60);
WiFiManagerParameter pForget("forget", "Erase what Grok remembers (saved facts and the last conversation)", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pGrokClose("</div>");
WiFiManagerParameter pTz("tz", "Time zone (POSIX). US Central = CST6CDT,M3.2.0,M11.1.0; Eastern = EST5EDT,M3.2.0,M11.1.0", "", 63);
WiFiManagerParameter pH24("h24", "24-hour clock", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pFlip("flip", "Turn the picture upside down", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
// The glucose source is picked with a card per source; the settings of the chosen one open under its card (the
// script at the end of the section). The hidden "gsrc" field carries the choice.
WiFiManagerParameter pGlIntro(
    "<hr><h3>Glucose</h3><style>.pick{display:flex;gap:10px;align-items:center;border:1px solid #888;"
    "border-radius:8px;padding:10px;margin:8px 0;cursor:pointer}.pick input{width:auto;margin:0}"
    ".pick:has(input:checked){border-color:#1fa3ec;border-width:2px}.pick small{display:block;color:#888}"
    ".more{margin:0 0 10px 10px;padding-left:12px;border-left:3px solid #1fa3ec}label[for=gsrc]+br{display:none}</style>"
    "<p><b>Not a medical device:</b> never use it for treatment decisions or as your only alert. Pick where the "
    "glucose comes from; its settings open below it.</p>"
    "<label class='pick'><input type='radio' name='gsrcpick' value='0' onchange='gsrcShow()'><span>Off<small>No "
    "glucose screen: Grok's own screen shows when idle</small></span></label>");
WiFiManagerParameter pSrc("gsrc", "", "", 1, "type='hidden'");
WiFiManagerParameter pNsOpen(
    "<label class='pick'><input type='radio' name='gsrcpick' value='1' onchange='gsrcShow()'><span>Gluroo (or "
    "another Nightscout site)<small>Glucose, trend and graph, with boluses, carbs, IOB and the forecast</small>"
    "</span></label><div id='gsNs' class='more'><p>Gluroo app &rarr; Settings &rarr; Global Connect &rarr; "
    "Nightscout: copy the URL and the access token. A token is only ever sent to the address it was entered for: "
    "changing the address forgets it, so enter it again.</p>");
WiFiManagerParameter pUrl("url", "Gluroo URL (https://....ns.gluroo.com)", "", 199);
WiFiManagerParameter pToken("token", "Access token (blank keeps the saved one; - removes it)", "", 120,
                            "type='password' autocomplete='off'");
WiFiManagerParameter pDexOpen(
    "</div><label class='pick'><input type='radio' name='gsrcpick' value='2' onchange='gsrcShow()'><span>Dexcom "
    "Share<small>Glucose, trend and graph from Dexcom's servers</small></span></label><div id='gsDex' "
    "class='more'><p>Use the Dexcom account of the person wearing the sensor (the login in their Dexcom G6/G7 "
    "app), not a Follow account. Share must be on in their app. Dexcom Share has no boluses, carbs or IOB, so those "
    "and the forecast are off. Changing the username forgets the saved password. After a refused login the device "
    "stops trying until you save the details again, as Dexcom locks an account after several wrong passwords.</p>");
WiFiManagerParameter pDexUser("dexuser", "Dexcom username, email or phone", "", 80, "autocomplete='off'");
WiFiManagerParameter pDexPass("dexpw", "Dexcom password (blank keeps the saved one; - removes it)", "", 80,
                              "type='password' autocomplete='new-password'");
WiFiManagerParameter pDexOus("dexous", "Where the Dexcom account is", "", 1,
                             "type='hidden' data-yn='0:United States;1:Outside the United States'");
WiFiManagerParameter pAnyOpen("</div><div id='gsAny'><p><b>Display</b></p>");
WiFiManagerParameter pMmol("mmol", "Units on the screen (the targets below stay in mg/dL)", "", 1,
                          "type='hidden' data-yn='0:mg/dL;1:mmol/L'");
WiFiManagerParameter pLow("low", "Low target (mg/dL)", "", 4);
WiFiManagerParameter pHigh("high", "High target (mg/dL)", "", 4);
WiFiManagerParameter pUlow("ulow", "Urgent low (mg/dL, red)", "", 4);
WiFiManagerParameter pUhigh("uhigh", "Urgent high (mg/dL, red)", "", 4);
WiFiManagerParameter pStale("stale", "Show BG as stale (NO NEW BG) after this many minutes", "", 2);
WiFiManagerParameter pTreatOpen(
    "<div id='gsTreat'><p><b>Boluses, carbs and IOB</b> (Gluroo and Nightscout only)</p>");
WiFiManagerParameter pTreat("treat", "Show boluses, carbs and IOB", "", 1,
                           "type='hidden' data-yn='1:Yes;0:No' data-sec='secTreat'");
WiFiManagerParameter pTreatMore("<div id='secTreat'>");
WiFiManagerParameter pIob("iob", "Insulin action time for IOB (minutes)", "", 4);
WiFiManagerParameter pIsf("isf", "Correction factor, mg/dL per unit (for the estimated BG; 0 = hide it)", "", 4);
WiFiManagerParameter pCr("cr", "Carb ratio, grams per unit", "", 4);
WiFiManagerParameter pCarbMin("cabs", "Carb absorption time (minutes; absorption peaks at 40% of it)", "", 4);
WiFiManagerParameter pCPeak("cpeak", "Carbs absorb fastest at (minutes after eating)", "", 4);
WiFiManagerParameter pIDia("idia", "Insulin bell on the graph: action time (minutes)", "", 4);
WiFiManagerParameter pIPeak("ipeak", "Insulin bell: peak (minutes)", "", 4);
WiFiManagerParameter pSched("sched", "Scheduled basal, local time (e.g. 0:00=2.2,6:30=1.8,12:00=2.2)", "", 95);
WiFiManagerParameter pFuture("future", "Graph shows the next 2 hours of carbs and insulin", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pForecastWarn(
    "<p style='border:2px solid #c00;background:#fee;color:#600;padding:6px'><b>&#9888; Forecast warning:</b> the "
    "forecast depends 100% on every carb you eat being logged in Gluroo. Carbs eaten but not logged (snacks, drinks, "
    "low treatments) are invisible to it, so it shows a <b>false downward trend every time</b>, and est. is just as "
    "low. If you don't log carbs reliably, set this to 0.</p>");
WiFiManagerParameter pForecast("forecast", "Forecast BG line over the next 2 hours from carbs minus insulin", "", 1,
                               "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pTreatMoreClose("</div>");
WiFiManagerParameter pTreatClose("</div>");
WiFiManagerParameter pHistIdle("histidle", "After swiping back to older data, return to now after (seconds)", "", 4);
WiFiManagerParameter pGrokGlu("grokglu",
                              "Let Grok see a glucose summary: in or out of range, trend, how old, insulin on board and "
                              "carbs, never the number. Yes: Grok answers \"how am I doing?\" in its own voice. No: "
                              "nothing about your glucose goes to xAI; asking Grok plays the device's own recorded "
                              "read-out", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pGlScript(
    "</div><script>function gsrcShow(){var c=document.querySelector(\"input[name=gsrcpick]:checked\"),"
    "v=c?c.value:'0',f=function(i,on){document.getElementById(i).style.display=on?'':'none'};"
    "document.getElementById('gsrc').value=v;f('gsNs',v=='1');f('gsDex',v=='2');f('gsAny',v!='0');"
    "f('gsTreat',v=='1')};(function(){var v=document.getElementById('gsrc').value||'0',"
    "r=document.querySelector(\"input[name=gsrcpick][value='\"+v+\"']\");if(r)r.checked=true;gsrcShow()})()"
    "</script>");
WiFiManagerParameter pCalIntro("<hr><h3>Home</h3><p><b>Calendar</b></p>");
WiFiManagerParameter pCalOn("calon", "Use a calendar", "", 1, "type='hidden' data-yn='1:Yes;0:No' data-sec='secCal'");
WiFiManagerParameter pCalOpen(
    "<div id='secCal'><p>In Google Calendar on a computer, open Settings, pick the calendar under "
    "<i>Settings for my calendars</i>, and copy <i>Secret address in iCal format</i>. Grok Bot reads it every "
    "10 minutes and announces meetings before they start.</p>");
WiFiManagerParameter pCal("cal", "Calendar secret iCal address (blank keeps the saved one; - removes it)", "", 300,
                          "type='password'");
WiFiManagerParameter pLead("lead", "Announce meetings this many minutes before (0 = off)", "", 2);
WiFiManagerParameter pCalClose("</div>");
WiFiManagerParameter pHaIntro("<hr><p><b>Smart home (Home Assistant)</b></p>");
WiFiManagerParameter pHaOn("haon", "Use Home Assistant", "", 1, "type='hidden' data-yn='1:Yes;0:No' data-sec='secHa'");
WiFiManagerParameter pHaOpen(
    "<div id='secHa'><p>The address you open Home Assistant at, and a long-lived access "
    "token (your Home Assistant profile, <i>Security</i> tab, <i>Create token</i>). Grok controls the devices "
    "exposed to Assist (Settings &gt; Voice assistants &gt; Expose); Smart Life devices come in through Home "
    "Assistant's Tuya integration.</p>");
WiFiManagerParameter pHaUrl("haurl", "Home Assistant address, e.g. http://homeassistant.local:8123", "", 100);
WiFiManagerParameter pHaToken("hatok", "Home Assistant access token (blank keeps the saved one; - removes it; changing the address forgets it)", "",
                              300, "type='password'");
WiFiManagerParameter pHaClose("</div>");
WiFiManagerParameter pIcIntro("<hr><h3>Intercom</h3>");
WiFiManagerParameter pDevName("devname", "This device's name, e.g. Kitchen (also its address, grokbot-kitchen.local; kept when drop-in is off)", "",
                              24);
WiFiManagerParameter pIcOn("icon", "Use drop-in and announcements", "", 1, "type='hidden' data-yn='1:Yes;0:No' data-sec='secIc'");
WiFiManagerParameter pIcOpen(
    "<div id='secIc'><p>Give each Grok Bot in your home a name and the same house code (any "
    "phrase you like, the longer the better). Only devices with that code can drop in or announce; everything stays "
    "on your network and is encrypted with it.</p>");
WiFiManagerParameter pHouse("house", "House code (blank keeps the saved one; - removes it and turns drop-in off)", "",
                            64, "type='password'");
WiFiManagerParameter pDropIn("dropin", "Let the others drop in on this device", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
WiFiManagerParameter pIcClose("</div>");
WiFiManagerParameter pMusicIntro("<hr><h3>YouTube Music</h3>");
WiFiManagerParameter pMusOn("muson", "Use YouTube Music", "", 1, "type='hidden' data-yn='1:Yes;0:No' data-sec='secMus'");
WiFiManagerParameter pMusicOpen(
    "<div id='secMus'><p>The address of the music bridge on your home cluster and this device's token. "
    "Each device's token picks the YouTube account it plays from.</p>");
WiFiManagerParameter pMusicUrl("musurl", "Music bridge address, e.g. http://10.0.0.20:30480 (http only)", "", 100);
WiFiManagerParameter pMusicTok("mustok", "Music token (blank keeps the saved one; - removes it; changing the address forgets it)", "", 64,
                               "type='password'");
WiFiManagerParameter pMusicClose("</div>");
WiFiManagerParameter pAdminIntro(
    "<hr><h3>Settings password</h3><p>Without one, anyone on your WiFi can open these pages, change the settings or "
    "upload firmware. With one, the browser asks for it (user name <b>admin</b>). Forgot it? Hold the screen for "
    "6 seconds: the setup hotspot opens, and its pages need only the hotspot's own WiFi password.</p>");
WiFiManagerParameter pAdmin("adminpw", "New settings password (8 to 64 characters; blank keeps the current one)", "",
                            64, "type='password' minlength='8' autocomplete='new-password'");
WiFiManagerParameter pAdminClear("adminclear", "Remove the settings password", "", 1, "type='hidden' data-yn='1:Yes;0:No'");
// Yes/no settings are hidden fields with data-yn='value:label;value:label'; this script puts a radio button for each
// choice after the field and keeps the field's value in step. A one-time action (sign out, erase) starts at No.
WiFiManagerParameter pYesNo(
    "<style>.yn{display:flex;flex-wrap:wrap;gap:6px 18px;margin:4px 0 10px}.yn label{display:flex;gap:6px;"
    "align-items:center;cursor:pointer}.yn input{width:auto;margin:0}</style><script>(function(){"
    "document.querySelectorAll('input[data-yn]').forEach(function(h){var sec=function(){var e=h.dataset.sec&&"
    "document.getElementById(h.dataset.sec);if(e)e.style.display=h.value==='1'?'':'none'},"
    "box=document.createElement('div'),"
    "opts=h.dataset.yn.split(';'),found=false;box.className='yn';opts.forEach(function(o){var v=o.split(':')[0],"
    "l=document.createElement('label'),r=document.createElement('input');r.type='radio';r.name='yn_'+h.id;r.value=v;"
    "if(h.value===v){r.checked=true;found=true}r.onchange=function(){h.value=v;sec()};l.appendChild(r);"
    "l.appendChild(document.createTextNode(o.slice(v.length+1)));box.appendChild(l)});if(!found){"
    "var d=box.querySelector('input[value=\"0\"]');if(d){d.checked=true;h.value='0'}}"
    "h.parentNode.insertBefore(box,h.nextSibling);sec()})})()</script>");

int clampInt(const char* s, int lo, int hi, int fallback);
uint32_t micLogUntil = 0;  // serial "m": log the echo canceller until then
constexpr uint8_t MUSIC_DUCK_PCT = 20;  // the music's volume while Grok listens
// The glucose data the screen draws from (a copy of the feed's, in PSRAM) and the basal schedule.
glucose::Data* glu = nullptr;
uint32_t gluSeen = 0;
uint16_t schedSlots[48];  // scheduled basal per local half hour, u/hr x 100
bool haveSchedule = false;

// Hands the glucose settings to the feed. sourceChanged: the link or token changed, so old data is dropped.
void applyGlucose(bool sourceChanged) {
    glucose::configure(config, sourceChanged);
    glucose::setWindowHours(config.graphHours);
    haveSchedule = glucose::parseSchedule(config.basalSchedule, schedSlots);
}

void setNum(WiFiManagerParameter& p, int v) {
    char b[8];
    snprintf(b, sizeof b, "%d", v);
    p.setValue(b, p.getValueLength());
}

void fillParams() {
    pKey.setValue("", pKey.getValueLength());
    pSignOut.setValue("", 1);
    pName.setValue(config.agentName.c_str(), pName.getValueLength());
    pVoice.setValue(config.voice.c_str(), pVoice.getValueLength());
    pPersona.setValue(config.persona.c_str(), pPersona.getValueLength());
    setNum(pGrokOn, config.grokOn);
    setNum(pCalOn, config.calendarOn);
    setNum(pHaOn, config.homeOn);
    setNum(pIcOn, config.intercomOn);
    setNum(pMusOn, config.musicOn);
    setNum(pFollow, config.followUpSec);
    setNum(pWake, config.wakeWord);
    setNum(pChimes, config.chimes);
    setNum(pCaptions, config.captions);
    setNum(pSearch, config.webSearch);
    setNum(pVol, config.volume);
    setNum(pBright, config.brightness);
    pLocation.setValue(config.location.c_str(), pLocation.getValueLength());
    pForget.setValue("", 1);
    pTz.setValue(config.timezone.c_str(), pTz.getValueLength());
    setNum(pH24, config.use24h);
    setNum(pFlip, config.flip);
    pCal.setValue("", pCal.getValueLength());  // secrets are never echoed into the page
    setNum(pLead, config.meetingLeadMin);
    pHaUrl.setValue(config.haUrl.c_str(), pHaUrl.getValueLength());
    pMusicUrl.setValue(config.musicUrl.c_str(), pMusicUrl.getValueLength());
    pMusicTok.setValue("", pMusicTok.getValueLength());
    pHaToken.setValue("", pHaToken.getValueLength());
    pDevName.setValue(config.deviceName.c_str(), pDevName.getValueLength());
    pHouse.setValue("", pHouse.getValueLength());
    setNum(pDropIn, config.allowDropIn);
    setNum(pNight, config.nightBrightness);
    setNum(pNStart, config.nightStart);
    setNum(pNEnd, config.nightEnd);
    setNum(pSrc, (int)config.source);
    pUrl.setValue(config.url.c_str(), pUrl.getValueLength());
    pToken.setValue("", pToken.getValueLength());
    pDexUser.setValue(config.dexUser.c_str(), pDexUser.getValueLength());
    pDexPass.setValue("", pDexPass.getValueLength());
    setNum(pDexOus, config.dexOutsideUs);
    pAdmin.setValue("", pAdmin.getValueLength());
    pAdminClear.setValue("", 1);
    setNum(pMmol, config.units == Units::MmolL);
    setNum(pLow, config.limits.low);
    setNum(pHigh, config.limits.high);
    setNum(pUlow, config.limits.urgentLow);
    setNum(pUhigh, config.limits.urgentHigh);
    setNum(pStale, config.staleMinutes);
    setNum(pTreat, config.treatments);
    setNum(pIob, config.iobMinutes);
    setNum(pIsf, config.isf);
    setNum(pCr, config.carbRatio);
    setNum(pCarbMin, config.carbMinutes);
    setNum(pCPeak, config.carbPeakMin);
    setNum(pIDia, config.insulinDiaMin);
    setNum(pIPeak, config.insulinPeakMin);
    pSched.setValue(config.basalSchedule.c_str(), pSched.getValueLength());
    setNum(pFuture, config.futureStrip);
    setNum(pForecast, config.forecast);
    setNum(pHistIdle, config.historyIdleSec);
    setNum(pGrokGlu, config.grokSeesGlucose);
}

// The glucose half of the settings page. True when the data source changed (what was fetched no longer applies).
bool saveGlucoseParams() {
    const GlucoseSource src = (GlucoseSource)clampInt(pSrc.getValue(), 0, 2, (int)config.source);
    bool changed = src != config.source;
    config.source = src;
    String url = pUrl.getValue();
    url.trim();
    // A token pasted as part of the address moves to the token setting: the address is shown on this page, a
    // token never is.
    String token = pToken.getValue();
    token.trim();
    if (token.isEmpty()) {
        char fromUrl[121];
        nightscout::tokenFromUrl(url.c_str(), fromUrl, sizeof fromUrl);
        token = fromUrl;
    }
    url.remove(nightscout::urlLengthWithoutQuery(url.c_str()));
    // A saved token is only ever sent to the site it was entered for.
    if (url != config.url) {
        changed = true;
        config.url = url;
        config.token = "";
    }
    if (token == "-") {
        changed = changed || config.token.length();
        config.token = "";
    } else if (token.length()) {
        changed = true;
        config.token = token;
    }
    // Likewise a Dexcom password, with its account.
    String dexUser = pDexUser.getValue();
    dexUser.trim();
    if (dexUser != config.dexUser) {
        changed = true;
        config.dexUser = dexUser;
        config.dexPass = "";
    }
    const String dexPass = pDexPass.getValue();  // not trimmed: a password may have spaces
    if (dexPass == "-") {
        changed = changed || config.dexPass.length();
        config.dexPass = "";
    } else if (dexPass.length()) {
        changed = true;
        config.dexPass = dexPass;
    }
    const bool ous = clampInt(pDexOus.getValue(), 0, 1, config.dexOutsideUs);
    changed = changed || ous != config.dexOutsideUs;
    config.dexOutsideUs = ous;
    config.units = clampInt(pMmol.getValue(), 0, 1, config.units == Units::MmolL) ? Units::MmolL : Units::MgDl;
    config.limits.low = clampInt(pLow.getValue(), 40, 200, config.limits.low);
    config.limits.high = clampInt(pHigh.getValue(), 80, 400, config.limits.high);
    config.limits.urgentLow = clampInt(pUlow.getValue(), 40, 100, config.limits.urgentLow);
    config.limits.urgentHigh = clampInt(pUhigh.getValue(), 150, 401, config.limits.urgentHigh);
    config.staleMinutes = clampInt(pStale.getValue(), 6, 60, config.staleMinutes);
    config.treatments = clampInt(pTreat.getValue(), 0, 1, config.treatments);
    config.iobMinutes = clampInt(pIob.getValue(), 120, 480, config.iobMinutes);
    config.isf = clampInt(pIsf.getValue(), 0, 400, config.isf);
    config.carbRatio = clampInt(pCr.getValue(), 1, 150, config.carbRatio);
    config.carbMinutes = clampInt(pCarbMin.getValue(), 60, 480, config.carbMinutes);
    config.carbPeakMin = clampInt(pCPeak.getValue(), 15, config.carbMinutes * 2 / 5, config.carbPeakMin);
    config.insulinDiaMin = clampInt(pIDia.getValue(), 120, 480, config.insulinDiaMin);
    config.insulinPeakMin = clampInt(pIPeak.getValue(), 30, config.insulinDiaMin * 2 / 5, config.insulinPeakMin);
    String sched = pSched.getValue();
    sched.trim();
    if (sched.length()) config.basalSchedule = sched;
    config.futureStrip = clampInt(pFuture.getValue(), 0, 1, config.futureStrip);
    config.forecast = clampInt(pForecast.getValue(), 0, 1, config.forecast);
    config.historyIdleSec = clampInt(pHistIdle.getValue(), 10, 3600, config.historyIdleSec);
    config.grokSeesGlucose = clampInt(pGrokGlu.getValue(), 0, 1, config.grokSeesGlucose);
    config.nightBrightness = clampInt(pNight.getValue(), 0, 100, config.nightBrightness);
    config.nightStart = clampInt(pNStart.getValue(), 0, 23, config.nightStart);
    config.nightEnd = clampInt(pNEnd.getValue(), 0, 23, config.nightEnd);
    return changed;
}

// This device's name for drop-in: the one set, or "Grok Bot" and the end of its MAC address.
String deviceName() {
    if (config.deviceName.length()) return config.deviceName;
    char id[6];
    snprintf(id, sizeof id, "%04x", (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));
    return String("Grok Bot ") + id;
}

// This device's own name on the network, so several Grok Bots don't all claim grokbot.local: "grokbot-" and the
// device name made safe for DNS ("Kitchen" -> grokbot-kitchen), or the hotspot's six characters until it has a name.
String hostName() {
    String s;
    for (char c : config.deviceName) {
        c = tolower((unsigned char)c);
        if (isalnum((unsigned char)c)) s += c;
        else if (s.length() && s[s.length() - 1] != '-') s += '-';
    }
    while (s.endsWith("-")) s.remove(s.length() - 1);
    if (s.length() > 40) s.remove(40);
    while (s.endsWith("-")) s.remove(s.length() - 1);
    return "grokbot-" + (s.length() ? s : hotspotId);
}

// mDNS under hostName(), and grokbot.local as well when nothing else on the network answers to it (a home with
// one Grok Bot keeps the short address). Run when the device comes online and when its name changes.
void startMdns() {
    MDNS.end();
    shortName = false;
    mdnsHost = hostName();
    if (!MDNS.begin(mdnsHost.c_str())) {
        Serial.println("[mdns] failed to start");
        return;
    }
    MDNS.addService("http", "tcp", 80);
    esp_ip4_addr_t other;
    if (mdns_query_a("grokbot", 1500, &other) == ESP_OK) {
        Serial.printf("[mdns] %s.local (grokbot.local is taken by " IPSTR ")\n", mdnsHost.c_str(), IP2STR(&other));
        return;
    }
    mdns_ip_addr_t self = {};
    self.addr.type = ESP_IPADDR_TYPE_V4;
    self.addr.u_addr.ip4.addr = (uint32_t)WiFi.localIP();
    shortName = mdns_delegate_hostname_add("grokbot", &self) == ESP_OK;
    Serial.printf("[mdns] %s.local%s\n", mdnsHost.c_str(), shortName ? " and grokbot.local" : "");
}

void applyIntercom() {
    intercom::configure(deviceName(), config.intercomOn ? config.houseCode : String(), config.allowDropIn);
}

// The optional sections, as turned on or off on the settings page.
void applyServices() {
    music::configure(config.musicOn ? config.musicUrl : String(), config.musicToken);
    calendar::setUrl(config.calendarOn ? config.calendarUrl : String());
    home::configure(config.homeOn ? config.haUrl : String(), config.haToken);
    applyIntercom();
}

bool intercomBusy() {
    return intercom::call() != intercom::Call::None || intercom::recording() != intercom::Rec::None ||
           intercom::playingAnnouncement();
}

int clampInt(const char* s, int lo, int hi, int fallback) {
    if (!s || !*s) return fallback;
    const int v = atoi(s);
    return v < lo ? lo : v > hi ? hi : v;
}

void applyMic() {
    audio::setMic(!config.muted);
    wake::setEnabled(!config.muted);
    wake::setDetect(config.wakeWord && config.grokOn);
}

void onSaveParams() {
    String key = pKey.getValue();
    key.trim();
    if (key.length()) {
        config.apiKey = key;
        keyState = KeyState::Unknown;
        keyCheckPending = true;
    }
    if (!strcmp(pSignOut.getValue(), "1")) {
        config.apiKey = "";
        keyState = KeyState::Unknown;
        grok::end();
    }
    const bool grokWas = config.grokOn;
    config.grokOn = clampInt(pGrokOn.getValue(), 0, 1, config.grokOn);
    if (grokWas && !config.grokOn) grok::end();
    if (!grokWas && config.grokOn && config.hasKey()) {
        keyState = KeyState::Unknown;
        keyCheckPending = true;
    }
    config.calendarOn = clampInt(pCalOn.getValue(), 0, 1, config.calendarOn);
    config.homeOn = clampInt(pHaOn.getValue(), 0, 1, config.homeOn);
    config.intercomOn = clampInt(pIcOn.getValue(), 0, 1, config.intercomOn);
    config.musicOn = clampInt(pMusOn.getValue(), 0, 1, config.musicOn);
    String name = pName.getValue();
    name.trim();
    config.agentName = name.length() ? name : "Grok";
    String voice = pVoice.getValue();
    voice.trim();
    voice.toLowerCase();
    config.voice = voice.length() ? voice : "ara";
    config.persona = pPersona.getValue();
    config.followUpSec = clampInt(pFollow.getValue(), 0, 60, config.followUpSec);
    config.wakeWord = clampInt(pWake.getValue(), 0, 1, config.wakeWord);
    config.chimes = clampInt(pChimes.getValue(), 0, 1, config.chimes);
    config.captions = clampInt(pCaptions.getValue(), 0, 1, config.captions);
    config.webSearch = clampInt(pSearch.getValue(), 0, 1, config.webSearch);
    config.volume = clampInt(pVol.getValue(), 0, 100, config.volume);
    config.brightness = clampInt(pBright.getValue(), 5, 100, config.brightness);
    String loc = pLocation.getValue();
    loc.trim();
    config.location = loc;
    if (!strcmp(pForget.getValue(), "1")) memory::eraseAll();
    String tz = pTz.getValue();
    tz.trim();
    if (tz.length()) config.timezone = tz;
    config.use24h = clampInt(pH24.getValue(), 0, 1, config.use24h);
    config.flip = clampInt(pFlip.getValue(), 0, 1, config.flip);
    String cal = pCal.getValue();
    cal.trim();
    if (cal == "-") config.calendarUrl = "";
    else if (cal.length()) config.calendarUrl = cal;
    config.meetingLeadMin = clampInt(pLead.getValue(), 0, 60, config.meetingLeadMin);
    // A saved token is only ever sent to the address it was entered for: changing the address forgets it, so a page
    // that changed the address could not have the token sent to a server of its choosing.
    String haUrl = pHaUrl.getValue();
    haUrl.trim();
    if (haUrl != config.haUrl) config.haToken = "";
    config.haUrl = haUrl;
    String haTok = pHaToken.getValue();
    haTok.trim();
    if (haTok == "-") config.haToken = "";
    else if (haTok.length()) config.haToken = haTok;
    String devName = pDevName.getValue();
    devName.trim();
    const bool renamed = devName != config.deviceName;
    config.deviceName = devName;
    String house = pHouse.getValue();
    house.trim();
    if (house == "-") config.houseCode = "";
    else if (house.length()) config.houseCode = house;
    config.allowDropIn = clampInt(pDropIn.getValue(), 0, 1, config.allowDropIn);
    String musUrl = pMusicUrl.getValue();
    musUrl.trim();
    if (musUrl != config.musicUrl) config.musicToken = "";
    config.musicUrl = musUrl;
    String musTok = pMusicTok.getValue();
    musTok.trim();
    if (musTok == "-") config.musicToken = "";
    else if (musTok.length()) config.musicToken = musTok;
    const bool glucoseSource = saveGlucoseParams();
    if (!strcmp(pAdminClear.getValue(), "1")) {
        config.setAdminPassword("");
        Serial.println("[setup] settings password removed");
    } else if (webguard::plainText(pAdmin.getValue(), webguard::ADMIN_PASSWORD_MIN, webguard::ADMIN_PASSWORD_MAX)) {
        config.setAdminPassword(pAdmin.getValue());
        Serial.println("[setup] settings password set");
    } else if (*pAdmin.getValue()) {
        Serial.println("[setup] settings password not changed: 8 to 64 plain characters");
    }
    config.save();
    applyGlucose(glucoseSource);
    applyServices();

    audio::setVolume(config.volume);
    appliedBrightness = -1;  // applyBrightness() sets it, by day or night
    applyMic();
    setenv("TZ", config.timezone.c_str(), 1);
    tzset();
    if (renamed) {
        WiFi.setHostname(hostName().c_str());  // the router sees it at the next DHCP renewal
        if (online) startMdns();
    }
    fillParams();  // never echo the key back into the page
    forceFull = true;
    gview::invalidate();  // targets, units or flip may have changed
    Serial.println("[setup] settings saved");
}

// The setup hotspot's password: 10 random characters, made once and kept in NVS, shown on the screen.
String hotspotPassword() {
    Preferences p;
    p.begin("grokbot", false);
    String pass = p.getString("appass", "");
    if (pass.length() != 10) {
        static const char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";  // no 0/o, 1/l/i: easy to read
        pass = "";
        for (int i = 0; i < 10; i++) pass += alphabet[esp_random() % (sizeof alphabet - 1)];
        p.putString("appass", pass);
    }
    p.end();
    return pass;
}

// ---- Who may use the pages ------------------------------------------------------------------------------------
// Every request to the web server (WiFiManager's pages and the update page) passes through PageGuard first, as in
// GlucoCube: requests by another site's name (DNS rebinding) and requests sent by other web pages are refused, and
// the optional settings password is asked for. Requests through the setup hotspot are let through: it has its own
// WiFi password, shown only on this device's screen, so holding the screen to open it is the way back in when the
// password is forgotten.
constexpr uint32_t WRONG_PASSWORD_FORGET_MS = 15 * 60 * 1000UL;
uint32_t wrongPasswordMs = 0;  // when the last wrong settings password arrived (0 = none)
uint8_t wrongPasswords = 0;    // wrong ones in a row

bool viaHotspot(WebServer& s) {
    return (WiFi.getMode() & WIFI_AP) && s.client().localIP() == WiFi.softAPIP();
}

bool addressedToUs(WebServer& s) {
    const String host = s.hostHeader();
    const String ip = WiFi.localIP().toString();
    return webguard::hostIsDevice(host.c_str(), ip.c_str(), hostName().c_str()) ||
           (shortName && webguard::hostIsDevice(host.c_str(), ip.c_str(), "grokbot"));
}

// A request that changes something: everything but looking at a page.
bool changes(HTTPMethod m, const String& uri) {
    if (m != HTTP_GET && m != HTTP_HEAD) return true;
    for (const char* p : {"/paramsave", "/wifisave", "/restart", "/erase", "/exit", "/close"})
        if (uri == p) return true;
    return false;
}

// Browsers name the page a request came from: Origin (on every POST from another site) and Sec-Fetch-Site.
bool fromOwnPage(WebServer& s, HTTPMethod m, const String& uri) {
    const String host = s.hostHeader();
    if (!webguard::originIsOwnPage(s.header("Origin").c_str(), host.c_str())) return false;
    if (!changes(m, uri)) return true;  // following a link here from elsewhere is fine; changing things is not
    const String site = s.header("Sec-Fetch-Site");
    if (site.length() && site != "same-origin" && site != "none") return false;
    // WiFiManager's forms post; a GET to these is a link or an image on another page, in a browser too old to say.
    return !(m == HTTP_GET && (uri == "/paramsave" || uri == "/wifisave"));
}

// The Basic credentials' password (any user name accepted, "admin" suggested), or "" when there are none.
String sentPassword(WebServer& s) {
    String auth = s.header("Authorization");
    if (!auth.startsWith("Basic ")) return String();
    auth = auth.substring(6);
    auth.trim();
    unsigned char out[200];
    size_t n = 0;
    if (auth.length() > 260 ||
        mbedtls_base64_decode(out, sizeof out - 1, &n, (const unsigned char*)auth.c_str(), auth.length()) != 0)
        return String();
    out[n] = 0;
    const char* colon = strchr((const char*)out, ':');
    return colon ? String(colon + 1) : String();
}

bool waitingAfterWrongPassword() {
    if (wrongPasswordMs == 0) return false;
    const uint32_t since = millis() - wrongPasswordMs;
    if (since >= WRONG_PASSWORD_FORGET_MS) {
        wrongPasswordMs = 0;
        wrongPasswords = 0;
        return false;
    }
    return since < webguard::wrongPasswordWaitMs(wrongPasswords);
}

// May this request go on? If not, and `answer` is set, the refusal is sent.
bool allowed(WebServer& s, HTTPMethod m, const String& uri, bool answer) {
    if (viaHotspot(s)) return true;
    if (!addressedToUs(s)) {
        if (answer) s.send(403, "text/plain", "Open Grok Bot by its IP address or its .local name.");
        return false;
    }
    if (!fromOwnPage(s, m, uri)) {
        if (answer) s.send(403, "text/plain", "Refused: the request came from another web page.");
        return false;
    }
    if (!config.hasAdminPassword()) return true;
    if (waitingAfterWrongPassword()) {
        if (answer) s.send(429, "text/plain", "Wrong password. Wait a moment and try again.");
        return false;
    }
    const bool sent = s.hasHeader("Authorization");
    if (sent && config.adminPasswordIs(sentPassword(s))) {
        wrongPasswordMs = 0;
        wrongPasswords = 0;
        return true;
    }
    if (answer) {
        if (sent) {
            wrongPasswordMs = millis() | 1;
            if (wrongPasswords < 255) wrongPasswords++;
        }
        s.requestAuthentication(BASIC_AUTH, "Grok Bot");
    }
    return false;
}

// First in the server's list, so every request comes here; an allowed one goes on to the handler after it that
// takes that path (or to WiFiManager's not-found page).
class PageGuard : public RequestHandler {
public:
    bool canHandle(HTTPMethod, String) override { return true; }
    bool canUpload(String uri) override {
        RequestHandler* d = after(HTTP_POST, uri);
        return d && d->canUpload(uri);
    }
    void upload(WebServer& s, String uri, HTTPUpload& up) override {
        if (up.status == UPLOAD_FILE_START) uploadOk = allowed(s, HTTP_POST, uri, false);
        if (!uploadOk) return;  // handle() sends the refusal once the body is in
        if (RequestHandler* d = after(HTTP_POST, uri)) d->upload(s, uri, up);
    }
    bool handle(WebServer& s, HTTPMethod m, String uri) override {
        if (!allowed(s, m, uri, true)) return true;
        // Never shown inside another site's page, where it could steer clicks on it.
        s.sendHeader("X-Frame-Options", "DENY");
        s.sendHeader("Content-Security-Policy", "frame-ancestors 'none'");
        RequestHandler* d = after(m, uri);
        return d ? d->handle(s, m, uri) : false;
    }

private:
    bool uploadOk = false;
    RequestHandler* after(HTTPMethod m, const String& uri) {
        for (RequestHandler* h = next(); h; h = h->next())
            if (h->canHandle(m, uri)) return h;
        return nullptr;
    }
};

// ---- Grok -------------------------------------------------------------------------------------------------------

// Asks xAI about the key (GET /v1/api-key): the "signed in" check.
KeyState checkKey(const String& key) {
    net::Guard g;  // one background HTTPS request at a time
    WiFiClientSecure tls;
    tls.setCACert(ROOT_CAS);
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(tls, "https://api.x.ai/v1/api-key")) return KeyState::Unknown;
    http.addHeader("Authorization", "Bearer " + key);
    const int code = http.GET();
    http.end();
    Serial.printf("[grok] key check: HTTP %d\n", code);
    if (code == 200) return KeyState::Ok;
    if (code == 400 || code == 401 || code == 403) return KeyState::Rejected;
    return KeyState::Unknown;  // offline, or xAI busy: let the conversation try
}

String instructions() {
    String s = "You are " + config.agentName +
               ", a friendly voice assistant built into a small desk display with a speaker and a microphone. "
               "Everything you say is spoken aloud, so talk naturally and keep answers short: one to three sentences "
               "unless the user asks for more. Don't use lists, markdown, links or emoji. After you answer, the user "
               "can reply without saying the wake word.";
    const time_t now = time(nullptr);
    if (now > 1700000000) {
        char when[64];
        strftime(when, sizeof when, "%A, %B %d, %Y, %H:%M", localtime(&now));
        s += String(" The local date and time is ") + when + ".";
    }
    if (config.webSearch)
        s += " You can search the web and X: do so for anything current or local, such as news, weather, sports, "
             "prices or what is happening nearby, rather than saying you don't know.";
    else
        s += " You can't search the web in this conversation.";
    if (config.location.length())
        s += " The user is in " + config.location + ": use it for weather and anything local unless they name another place.";
    s += " If the user asks how to change your settings, your WiFi or your name, tell them to open http://" +
         mdnsHost + ".local/ on a phone or computer on the same WiFi" +
         (WiFi.status() == WL_CONNECTED ? " (or http://" + WiFi.localIP().toString() + "/)" : String("")) +
         ", choose Setup, and save. Spell the address out naturally, saying dash and dot.";
    s += assistant::instructions();
    s += glucosetools::instructions();
    if (config.persona.length()) s += " " + config.persona;
    return s;
}

void showNotice(const String& s, uint32_t ms = 3500) {
    notice = s;
    noticeUntil = millis() + ms;
}

bool canTalk() {
    return !config.muted && config.grokOn && config.hasKey() && keyState != KeyState::Rejected &&
           WiFi.status() == WL_CONNECTED &&
           !intercomBusy();
}

// Starts a conversation; with a prompt, Grok speaks first (a reminder or meeting announcement).
void talk(const String& prompt = String()) {
    if (!config.grokOn) return showNotice("Grok is turned off in the settings");
    if (config.muted) return showNotice("The microphone is off. Tap it to turn it on");
    if (!config.hasKey() || keyState == KeyState::Rejected) return showNotice("Sign in first");
    if (WiFi.status() != WL_CONNECTED) return showNotice("No internet connection");
    if (intercomBusy()) return;
    voice::stop();  // a BG read-out still playing
    grok::Session s;
    s.prompt = prompt;
    s.functions = assistant::functionsJson();
    s.tool = assistant::call;
    s.onGoodbye = assistant::dismiss;
    s.keepOpen = assistant::ringing;
    s.onTranscript = memory::heard;
    s.onEnd = memory::conversationEnded;
    s.apiKey = config.apiKey;
    s.voice = config.voice;
    s.instructions = instructions();
    s.followUpSec = config.followUpSec;
    s.webSearch = config.webSearch;
    s.chimes = config.chimes;
    // Over music the conversation ducks it (see the loop), and the waits are shorter: 5 s for the first words
    // (often "Hey Grok" was only to interrupt) and for a follow-up after an answer, then it is back at full volume.
    if (music::active()) {
        s.firstTurnSec = 5;
        if (s.followUpSec > 5) s.followUpSec = 5;
    }
    grok::start(s);
}

bool onMainScreen();

// The alarm's voice: "Your eggs timer is done", in a new conversation or the open one.
bool alarmSpeak(const String& prompt) {
    if (!canTalk() || !onMainScreen()) return false;
    if (!grok::active()) {
        talk(prompt);
        return true;
    }
    if (grok::state() != grok::State::Listening || grok::userSpeaking()) return false;
    grok::say(prompt);
    return true;
}

// ---- WiFi -------------------------------------------------------------------------------------------------------

void onConnected() {
    online = true;
    Serial.printf("[wifi] online, %s\n", WiFi.localIP().toString().c_str());
    configTzTime(config.timezone.c_str(), "pool.ntp.org", "time.google.com");
    startMdns();
    wm.startWebPortal();
    keyCheckPending = config.hasKey() && config.grokOn;
    forceFull = true;
}

void openHotspot() {
    Serial.println("[setup] hotspot opened by long press");
    grok::end();
    wm.stopWebPortal();
    wm.setConfigPortalTimeout(600);
    portalByUser = true;
    wm.startConfigPortal(apName.c_str(), apPass.c_str());
    forceFull = true;
}

// Retries the saved network every 20 s while offline and no setup hotspot is open.
void keepWifi() {
    static uint32_t lastBegin = 0;
    if (WiFi.status() == WL_CONNECTED || wm.getConfigPortalActive() || !wm.getWiFiIsSaved()) return;
    if (millis() - lastBegin < 20000) return;
    lastBegin = millis();
    Serial.println("[wifi] retrying the saved network");
    WiFi.mode(WIFI_STA);
    WiFi.begin();
}

// ---- Touch ------------------------------------------------------------------------------------------------------

bool onMainScreen() {
    return online && (!config.grokOn || (config.hasKey() && keyState != KeyState::Rejected)) &&
           !wm.getConfigPortalActive();
}

// The glucose screen is home when a glucose source is set and the device is online (signed in to Grok or not).
bool glucoseHome() { return online && glu && glucose::configured() && !wm.getConfigPortalActive(); }

// Grok's screen has something to show: a conversation (or its error), a call, an announcement, an alarm, a notice.
bool grokBusy() {
    return grok::active() || grok::state() == grok::State::Error || intercomBusy() || assistant::ringing() ||
           (int32_t)(noticeUntil - millis()) > 0;
}

bool glucoseOnScreen() {
    if (!glucoseHome()) return false;
    const uint32_t now = millis();
    if (grokBusy()) grokUntilMs = now + HAND_BACK_MS;
    if ((int32_t)(grokUntilMs - now) > 0) return false;
    if (!onMainScreen() && (int32_t)(signInUntilMs - now) > 0) return false;
    return true;
}

// Back to the glucose screen at once.
void handBack() {
    grokUntilMs = signInUntilMs = noticeUntil = 0;
}

// The microphone on the glucose screen: ask Grok, or show how to sign in first.
void askGrok() {
    if (!onMainScreen()) {
        signInUntilMs = millis() + 60000;
        return;
    }
    if (grok::active()) return;
    assistant::dismiss();  // clears a leftover alert line
    talk();
}

void onTap(int16_t x, int16_t y) {
    if (assistant::ringing()) return assistant::dismiss();  // any tap stops the alarm
    // During a drop-in a tap anywhere hangs up; while recording an announcement it sends it.
    if (intercom::call() != intercom::Call::None) return intercom::hangUp();
    const intercom::Rec r = intercom::recording();
    if (r == intercom::Rec::Waiting || r == intercom::Rec::Recording) return intercom::stopRecording();
    if (showingGlucose) {
        if (gview::tap(x, y) == gview::Action::AskGrok) askGrok();
        return;
    }
    if (!onMainScreen()) {  // the sign-in screen, opened from the glucose screen: a tap goes back
        if (glucoseHome()) handBack();
        return;
    }
    if (ui::inMic(x, y)) {
        config.muted = !config.muted;
        config.save();
        applyMic();
        if (config.muted) grok::end();
        Serial.printf("[mic] %s\n", config.muted ? "muted" : "on");
    } else if (ui::inAgent(x, y)) {
        if (!grok::active()) assistant::dismiss();  // clears a leftover alert line
        if (grok::state() == grok::State::Speaking) grok::interrupt();
        else if (!grok::active()) talk();
    } else if (glucoseHome()) {  // anywhere else (the BG badge too): back to the glucose screen
        if (grok::active()) grok::end();
        handBack();
    }
}

bool updateBoxShown() {
    String version;
    int left;
    return firmware::countingDown(version, left);
}

void handleTouch() {
    static bool wasDown = false, longDone = false;
    static uint32_t downMs = 0;
    static int16_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // where the finger went down and where it is now
    const bool down = touch::pressed();
    if (down) {
        int16_t x, y;
        touch::position(config.flip, x, y);
        if (!wasDown) {
            x0 = x;
            y0 = y;
            downMs = millis();
            longDone = false;
        }
        x1 = x;
        y1 = y;
        const bool still = abs(x1 - x0) < 30 && abs(y1 - y0) < 30;
        const uint32_t held = millis() - downMs;
        if (!longDone && held > 1000 && intercom::call() != intercom::Call::None) {
            longDone = true;
            intercom::hangUp();
        } else if (!longDone && held > 1000 && !showingGlucose && grok::active() && ui::inAgent(x0, y0)) {
            longDone = true;
            grok::end();
        } else if (!longDone && still && held > 6000) {
            longDone = true;
            openHotspot();
        }
    } else if (wasDown && !longDone) {
        const int dx = x1 - x0, dy = y1 - y0;
        if (music::active() && millis() - downMs >= 1500 && abs(dx) < 30 && abs(dy) < 30) {
            music::stopByUser();  // hold still 1.5 s (less than the 6 s for the hotspot): the music pauses
        } else if (updateBoxShown() && ui::inUpdateBox(x0, y0)) {  // the update box: only its Abort button
            if (abs(dx) < 30 && abs(dy) < 30 && ui::inUpdateAbort(x0, y0)) firmware::abortInstall();
        } else if (appliedBrightness == 0) {  // backlight off at night: a touch only lights the screen for 15 s
            wakeUntilMs = millis() + 15000;
        } else if (showingGlucose && abs(dx) >= 50 && abs(dx) > 2 * abs(dy)) {
            gview::swipe(dx > 0, y0);
        } else if (abs(dx) < 30 && abs(dy) < 30 && millis() - downMs < (showingGlucose ? 1500u : 800u)) {
            onTap(x0, y0);
        }
    }
    wasDown = down;
}

// Night dimming from the settings. Grok's screen at night is dim but never dark.
bool isNight(int hour) {
    if (config.nightStart == config.nightEnd) return false;
    if (config.nightStart < config.nightEnd) return hour >= config.nightStart && hour < config.nightEnd;
    return hour >= config.nightStart || hour < config.nightEnd;
}

void applyBrightness() {
    int want = config.brightness;
    const time_t t = time(nullptr);
    if (t > 1700000000) {
        struct tm lt;
        localtime_r(&t, &lt);
        if (isNight(lt.tm_hour)) {
            want = config.nightBrightness;
            if (!showingGlucose && want < 20) want = 20;
        }
    }
    if (want == 0 && wakeUntilMs && (int32_t)(millis() - wakeUntilMs) < 0) want = config.brightness;
    if (updateBoxShown() && want < config.brightness) want = config.brightness;  // so the Abort button can be seen
    if (want != appliedBrightness) {
        panel::setBrightness(want);
        appliedBrightness = want;
    }
}

// ---- Screen -----------------------------------------------------------------------------------------------------

void render() {
    const uint32_t now = millis();
    const bool busy = grok::active();
    if (now - lastFrameMs < (busy ? 33u : 66u)) return;
    lastFrameMs = now;

    // The glucose screen: kept up to date (the badge on Grok's screen uses it), drawn when it is home and changed.
    if (glu) {
        const Mic mic = config.muted                                       ? Mic::Muted
                        : intercom::wakeClaim() == intercom::Claim::Pending ? Mic::Heard
                                                                            : Mic::Listening;
        const String url = WiFi.status() == WL_CONNECTED ? "http://" + WiFi.localIP().toString() : String();
        gview::update(*glu, haveSchedule ? schedSlots : nullptr, mic, url, mdnsHost + ".local");
    }
    // An update about to install: a box with its countdown and Abort over whatever is on the screen, so the
    // glucose screen or Grok stay usable around it. Redrawn in full when its text changes (once a second).
    String updVersion;
    int updLeft = 0;
    const bool upd = firmware::countingDown(updVersion, updLeft);
    static int updShown = -1;
    static String updTitle, updLine;
    const bool updChanged = (upd ? updLeft : -1) != updShown;
    updShown = upd ? updLeft : -1;
    if (upd && updChanged) {
        updTitle = "Updating to v" + updVersion;
        updLine = "Restarting to install it in " + String(updLeft) + " s";
    }
    if (glucoseOnScreen()) {
        if (!showingGlucose || updChanged) gview::invalidate();
        showingGlucose = true;
        if (gview::needsDraw()) {
            gview::draw(*frame, u8);
            if (upd) ui::drawUpdateBox(*frame, u8, updTitle.c_str(), updLine.c_str());
            panel::push(frame->getBuffer(), config.flip);
        }
        forceFull = true;  // Grok's screen is sent whole when it comes back
        return;
    }
    showingGlucose = false;

    static String clock, status, caption, qr, line1, line2, line3, title, timers;
    static uint32_t capVersion = ~0u;
    static size_t captionLen = 0;
    ui::View v;
    if (wm.getConfigPortalActive() && (portalByUser || WiFi.status() != WL_CONNECTED)) {
        v.screen = ui::Screen::Hotspot;
        qr = "WIFI:T:WPA;S:" + apName + ";P:" + apPass + ";;";
        title = "Set up WiFi";
        line1 = "Scan to join the setup hotspot " + apName + ".";
        line2 = "Password: " + apPass;
        line3 = "Then choose your WiFi on the page that opens (or browse to 10.42.0.1).";
    } else if (!online) {
        v.screen = ui::Screen::Connecting;
        title = "Connecting to WiFi";
        line1 = "Hold the screen 6 seconds for WiFi setup";
    } else if (config.grokOn && (!config.hasKey() || keyState == KeyState::Rejected)) {
        v.screen = ui::Screen::SignIn;
        const String url = "http://" + WiFi.localIP().toString() + "/param";
        qr = url;
        title = "Sign in to Grok";
        line1 = "Scan with your phone, or open " + url;
        line2 = keyState == KeyState::Rejected ? "xAI rejected the saved API key. Paste a new one."
                                               : "Paste an xAI API key from console.x.ai.";
        line3 = "The key stays on this device.";
    } else {
        v.screen = ui::Screen::Main;
        v.mic = config.muted ? ui::Mic::Muted : busy ? ui::Mic::Live : ui::Mic::Idle;
        const grok::State s = grok::state();
        switch (s) {
            case grok::State::Idle: v.agent = ui::Agent::Idle; break;
            case grok::State::Connecting:  // the microphone is already capturing: show it as listening
            case grok::State::Listening: v.agent = ui::Agent::Listening; break;
            case grok::State::Thinking: v.agent = ui::Agent::Thinking; break;
            case grok::State::Speaking: v.agent = ui::Agent::Speaking; break;
            case grok::State::Error: v.agent = ui::Agent::Error; break;
        }
        v.name = config.agentName.c_str();
        static String peerName;
        const intercom::Call call = intercom::call();
        const intercom::Rec rec = intercom::recording();
        static String alertLine;
        alertLine = assistant::alertLine();
        timers = assistant::timersText();
        v.timers = timers.c_str();
        v.alert = assistant::ringing();
        if (call != intercom::Call::None) {
            peerName = intercom::peer();
            v.name = peerName.c_str();
            v.mic = config.muted ? ui::Mic::Muted : ui::Mic::Live;
            v.agent = call == intercom::Call::Calling ? ui::Agent::Thinking
                      : intercom::hearingPeer()       ? ui::Agent::Speaking
                                                      : ui::Agent::Listening;
        } else if (rec == intercom::Rec::Waiting || rec == intercom::Rec::Recording) {
            v.mic = ui::Mic::Live;
            v.agent = ui::Agent::Listening;
        } else if (rec == intercom::Rec::Sending) {
            v.agent = ui::Agent::Thinking;
        } else if (intercom::playingAnnouncement()) {
            peerName = intercom::announcementFrom();
            v.name = peerName.c_str();
            v.agent = ui::Agent::Speaking;
        }
        if ((int32_t)(noticeUntil - now) > 0) status = notice;
        else if (call == intercom::Call::Calling) status = "Dropping in on " + peerName + "...";
        else if (call == intercom::Call::Live) status = "Drop-in with " + peerName + "  -  tap to hang up";
        else if (rec == intercom::Rec::Pending || rec == intercom::Rec::Waiting) status = "Say your announcement";
        else if (rec == intercom::Rec::Recording) status = "Recording...  tap to send";
        else if (rec == intercom::Rec::Sending) status = "Sending the announcement...";
        else if (intercom::playingAnnouncement()) status = "Announcement from " + peerName;
        else if (alertLine.length() && (s == grok::State::Idle || s == grok::State::Error)) status = alertLine;
        else if (s == grok::State::Error) status = grok::errorText();
        else if (s == grok::State::Connecting || s == grok::State::Listening) status = "Listening...";
        else if (s == grok::State::Thinking) status = "Thinking...";
        else if (s == grok::State::Speaking) status = "";
        else if (config.muted) status = "Microphone off";
        else if (WiFi.status() != WL_CONNECTED) status = "No internet connection";
        else status = config.wakeWord ? "Say \"Hey Grok\" or tap me" : "Tap me to talk";
        if (config.captions && s == grok::State::Speaking && rec == intercom::Rec::None) {
            const String c = grok::caption();  // grows as the speech plays
            if (grok::captionVersion() != capVersion || c.length() != captionLen) {
                capVersion = grok::captionVersion();
                captionLen = c.length();
                caption = ui::printable(c);
            }
        } else {
            caption = "";
        }
        v.caption = caption.c_str();
        v.micLevel = wake::level() / 255.0f;
        v.outLevel = audio::level() / 255.0f;
        const time_t t = time(nullptr);
        if (t > 1700000000) {
            struct tm lt;
            localtime_r(&t, &lt);
            char b[12];
            if (config.use24h) snprintf(b, sizeof b, "%02d:%02d", lt.tm_hour, lt.tm_min);
            else snprintf(b, sizeof b, "%d:%02d %s", lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
            clock = b;
        } else {
            clock = "";
        }
    }
    v.status = status.c_str();
    v.clock = clock.c_str();
    v.qr = qr.c_str();
    v.title = title.c_str();
    v.line1 = line1.c_str();
    v.line2 = line2.c_str();
    v.line3 = line3.c_str();

    const uint32_t t0 = micros();
    ui::draw(*frame, u8, v, now);
    // The latest BG under the microphone, so it never disappears behind Grok (outside the animated band).
    const bool badge = v.screen == ui::Screen::Main && glucoseHome();
    if (badge) drawBgBadge(*frame, u8, gview::state(), 0, 104, 112);
    if (upd) ui::drawUpdateBox(*frame, u8, updTitle.c_str(), updLine.c_str());  // every frame: the band push covers it
    if (updChanged) forceFull = true;
    const uint32_t t1 = micros();
    const uint32_t h = ui::staticHash(v) ^ (badge ? badgeKey(gview::state()) * 2654435761u : 0);
    if (forceFull || h != lastHash) {
        panel::push(frame->getBuffer(), config.flip);
        lastHash = h;
        forceFull = false;
    } else if (v.screen == ui::Screen::Main || v.screen == ui::Screen::Connecting) {
        panel::pushRegion(frame->getBuffer(), ui::ANIM_X, ui::ANIM_Y, ui::ANIM_W, ui::ANIM_H, config.flip);
    }
    // Frame cost, every 5 s: drawing and sending, in ms.
    static uint32_t frames = 0, drawUs = 0, pushUs = 0, agentSum = 0, lastLog = 0;
    frames++;
    drawUs += t1 - t0;
    agentSum += ui::agentUs;
    pushUs += micros() - t1;
    if (millis() - lastLog > 5000) {
        Serial.printf("[ui] %u frames, draw %.1f ms (character %.1f), push %.1f ms\n", (unsigned)frames,
                      drawUs / 1000.f / frames, agentSum / 1000.f / frames, pushUs / 1000.f / frames);
        frames = drawUs = pushUs = agentSum = 0;
        lastLog = millis();
    }
}

// Draw time of each character state, logged at start-up (the screen isn't touched).
void benchmark() {
    const char* names[] = {"idle", "connecting", "listening", "thinking", "speaking", "error"};
    for (int a = 0; a < 6; a++) {
        ui::View v;
        v.screen = ui::Screen::Main;
        v.agent = (ui::Agent)a;
        v.micLevel = v.outLevel = 0.7f;
        uint32_t agent = 0;
        const uint32_t t0 = micros();
        for (int i = 0; i < 10; i++) {
            ui::draw(*frame, u8, v, i * 33);
            agent += ui::agentUs;
        }
        Serial.printf("[bench] %-10s draw %.1f ms, character %.1f ms\n", names[a], (micros() - t0) / 10000.f,
                      agent / 10000.f);
    }
}

}  // namespace

// TLS buffers in PSRAM: each connection (xAI's WebSocket, Gluroo, the calendar, Home Assistant) needs ~40 KB, and
// two at once ran internal RAM out ("SSL - Memory allocation failed") and left it too fragmented for the next.
// Small allocations stay internal, where they are faster.
void* tlsCalloc(size_t n, size_t size) {
    void* p = n * size >= 256 ? heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
    if (!p) p = heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_calloc(n, size, MALLOC_CAP_8BIT);
    return p;
}
void tlsFree(void* p) { heap_caps_free(p); }

// While firmware installs: the Connecting screen with what is happening under the agent.
void showUpdate(const char* title, const char* line) {
    if (!frame || !frame->getBuffer()) return;
    ui::View v;
    v.screen = ui::Screen::Connecting;
    v.title = title;
    v.line1 = line;
    ui::draw(*frame, u8, v, millis());
    panel::push(frame->getBuffer(), config.flip);
    // At start-up the backlight is still off (the main loop sets it): without this the install ran on a dark
    // screen, which looked like the display had died.
    if (appliedBrightness <= 0) {
        appliedBrightness = config.brightness > 20 ? config.brightness : 60;
        panel::setBrightness(appliedBrightness);
    }
}

void setup() {
    mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree);
    Serial.begin(115200);
    delay(200);
    Serial.printf("\nGrok Bot %s, PSRAM %u bytes free\n", GROKBOT_VERSION, (unsigned)ESP.getFreePsram());

    panel::begin();
    frame = new GFXcanvas16(panel::WIDTH, panel::HEIGHT);  // 300 KB: lands in PSRAM
    if (frame->getBuffer() == nullptr) Serial.println("[display] no memory for the frame buffer");
    u8.begin(*frame);
    benchmark();
    Serial.printf("[touch] %s\n", touch::begin() ? "ok" : "not answering");

    config.load();
    // An automatic update restarted for this: install it now, before the rest takes its memory (restarts into it).
    firmware::installPending(showUpdate);
    audio::setVolume(config.volume);
    Serial.printf("[audio] %s\n", audio::begin() ? "ok" : "codec not answering");
    Serial.printf("[wake] %s\n", wake::begin() ? "ready" : "model not available (tap to talk still works)");
    applyMic();
    grok::begin();
    memory::begin();
    assistant::begin();
    assistant::setSpeaker(alarmSpeak);
    calendar::begin();
    Serial.printf("[voice] %s\n", voice::begin() ? "clips ready" : "clips missing: the BG read-out is off");
    glucose::begin();
    gview::begin();
    glucosetools::begin();
    music::begin();
    if (void* m = heap_caps_malloc(sizeof(glucose::Data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) glu = new (m) glucose::Data();
    applyGlucose(false);
    intercom::begin();
    applyServices();  // music, calendar, Home Assistant and intercom, each if turned on
    setenv("TZ", config.timezone.c_str(), 1);
    tzset();
    panel::setBrightness(config.brightness);

    const uint64_t mac = ESP.getEfuseMac();
    char id[8];
    snprintf(id, sizeof id, "%06x", (unsigned)((mac >> 24) & 0xFFFFFF));
    hotspotId = id;
    apName = String("GrokBot-") + id;
    apPass = hotspotPassword();

    render();

    WiFi.mode(WIFI_STA);
    WiFi.setHostname(hostName().c_str());  // shown in the router's list of devices
    WiFi.setSleep(false);  // modem sleep adds latency to streamed audio
    fillParams();
    for (WiFiManagerParameter* p :
         {&pIntro, &pGrokOn, &pGrokOpen, &pKey, &pSignOut, &pName, &pVoice, &pPersona, &pFollow, &pWake, &pChimes,
          &pCaptions, &pSearch, &pLocation, &pForget, &pGrokClose,
          &pScreenHead, &pVol, &pBright, &pNight, &pNStart, &pNEnd, &pTz, &pH24, &pFlip,
          &pGlIntro, &pSrc, &pNsOpen, &pUrl, &pToken, &pDexOpen, &pDexUser, &pDexPass, &pDexOus, &pAnyOpen,
          &pMmol, &pLow, &pHigh, &pUlow, &pUhigh, &pStale, &pHistIdle, &pGrokGlu, &pTreatOpen, &pTreat, &pTreatMore, &pIob, &pIsf, &pCr,
          &pCarbMin, &pCPeak, &pIDia, &pIPeak, &pSched, &pFuture, &pForecastWarn, &pForecast, &pTreatMoreClose, &pTreatClose, &pGlScript,
          &pCalIntro, &pCalOn, &pCalOpen, &pCal, &pLead, &pCalClose,
          &pHaIntro, &pHaOn, &pHaOpen, &pHaUrl, &pHaToken, &pHaClose,
          &pIcIntro, &pIcOn, &pIcOpen, &pDevName, &pHouse, &pDropIn, &pIcClose,
          &pMusicIntro, &pMusOn, &pMusicOpen, &pMusicUrl, &pMusicTok, &pMusicClose,
          &pAdminIntro, &pAdmin, &pAdminClear, &pYesNo}) {
        wm.addParameter(p);
    }
    wm.setParamsPage(true);  // before setMenu(): it sets a menu of its own
    const char* menu[] = {"param", "wifi", "info", "custom", "restart"};
    wm.setMenu(menu, 5);
    wm.setCustomMenuHTML("<form action='/firmware' method='get'><button>Update firmware</button></form><br/>\n");
    wm.setWebServerCallback([] {
        // Before any page is added: the guard goes first in the list (WebServer deletes it with the server).
        static const char* headers[] = {"Origin", "Sec-Fetch-Site"};  // Authorization is always kept
        wm.server->collectHeaders(headers, 2);
        wm.server->addHandler(new PageGuard());
        firmware::addRoutes(*wm.server, showUpdate);
    });
    wm.setTitle("Grok Bot");
    wm.setSaveParamsCallback(onSaveParams);
    wm.setConfigPortalBlocking(false);
    wm.setConnectTimeout(60);
    // Its own subnet: the default 192.168.4.1 clashes with home networks on 192.168.4.x.
    wm.setAPStaticIPConfig(IPAddress(10, 42, 0, 1), IPAddress(10, 42, 0, 1), IPAddress(255, 255, 255, 0));
    wm.setDebugOutput(false);
    // With WiFi already saved, a failed join must not leave the device on the setup hotspot: close it after
    // 3 minutes and keep retrying the saved network (see keepWifi()).
    if (wm.getWiFiIsSaved()) wm.setConfigPortalTimeout(180);
    portalByUser = !wm.getWiFiIsSaved();
    if (wm.autoConnect(apName.c_str(), apPass.c_str())) onConnected();
}

void loop() {
    wm.process();
    // Development, on the serial port: "t" starts a conversation, as a tap on the agent does; "p<text>" and a
    // newline starts one with <text> as the user's first message (tests the tools without speaking).
    // Echo cancelling: "m" logs its levels once a second for 10 s, "e<0|1|2>" picks what the wake word hears over
    // music, "r" dumps the codec's registers.
    {
        static uint32_t lastLogMs = 0;
        if ((int32_t)(micLogUntil - millis()) > 0 && millis() - lastLogMs >= 1000) {
            lastLogMs = millis();
            float rms[4];
            uint32_t frames, maxUs;
            wake::stats(rms, frames, maxUs);
            const float cut = rms[2] > 0 ? 20 * log10f(rms[0] / rms[2]) : 0;
            Serial.printf("[echo] %u frames: mic %.0f, loopback %.0f, cancelled %.0f (-%.1f dB), suppressed %.0f; "
                          "slowest %u us; internal RAM %u free, largest %u\n",
                          (unsigned)frames, rms[0], rms[1], rms[2], cut, rms[3], (unsigned)maxUs,
                          (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                          (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        }
    }
    // Intercom: "h<code>" sets a house code until restart, "d<name>" drops in, "a" records an announcement,
    // "x" hangs up. Glucose: "g" shows what the last fetch did, "u<url>" fetches from that link until restart,
    // "f" sends the screen's frame buffer, "w" swipes back on the glucose graph.
    while (Serial.available()) {
        const int c = Serial.read();
        if (c == 'g') Serial.printf("[glucose] %s\n", glucose::status().c_str());
        if (c == 'm') micLogUntil = millis() + 10000;  // "m": echo canceller levels, once a second for 10 s
        if (c == 'e') {  // "e<0|1|2>": what "Hey Grok" is listened for on over music (see wake::setOverMusic)
            wake::setOverMusic((uint8_t)Serial.parseInt());
            Serial.printf("[wake] over music: %s\n", wake::getOverMusic() == 0 ? "plain microphone"
                                                      : wake::getOverMusic() == 1 ? "echo-cancelled"
                                                                                  : "cancelled and suppressed");
        }
        if (c == 'r') {  // "r": the codec's registers
            for (int r = 0; r <= 0x45; r++) Serial.printf("%02X=%02X%s", r, audio::reg(r), r % 16 == 15 ? "\n" : " ");
            Serial.println();
        }
        if (c == 'w') gview::swipe(true, 200);  // "w": as a swipe right on the graph (the hours before)
        if (c == 'f' && frame && frame->getBuffer()) {  // "f": what is on the screen, as raw RGB565 (for checks)
            Serial.printf("\nFRAME %d %d\n", (int)frame->width(), (int)frame->height());
            Serial.write((const uint8_t*)frame->getBuffer(), (size_t)frame->width() * frame->height() * 2);
            Serial.println("\nEND FRAME");
        }
        if (c == 'u') {  // "u<url>": glucose from that link until restart (tools/glucose/fake_nightscout.py)
            String url = Serial.readStringUntil('\n');
            url.trim();
            Config c;
            c.source = url.length() ? GlucoseSource::Nightscout : GlucoseSource::Off;
            c.url = url;
            glucose::configure(c, true);
            Serial.printf("[glucose] using %s until restart\n", url.length() ? url.c_str() : "nothing");
        }
        if (c == 't' && onMainScreen() && !grok::active()) talk();
        if (c == 'h') {
            String code = Serial.readStringUntil('\n');
            code.trim();
            intercom::configure(deviceName(), code, config.allowDropIn);
            Serial.println("[intercom] house code set until restart");
        }
        if (c == 'd') {
            String who = Serial.readStringUntil('\n');
            who.trim();
            const String m = intercom::match(who);
            if (m.length()) intercom::dropIn(m);
            else Serial.printf("[intercom] no device matches '%s' (online: %s)\n", who.c_str(), intercom::devices().c_str());
        }
        if (c == 'a') intercom::announce();
        if (c == 'x') intercom::hangUp();
        if (c == 'p') {
            String text = Serial.readStringUntil('\n');
            text.trim();
            if (onMainScreen() && !grok::active() && text.length()) {
                memory::heard("User", text.c_str());  // typed, but kept like speech for the last conversation
                talk(text);
            }
        }
    }
    // The hotspot opened by itself (saved WiFi slow to join) closes once WiFi is back.
    if (wm.getConfigPortalActive() && !portalByUser && WiFi.status() == WL_CONNECTED) {
        wm.stopConfigPortal();
        forceFull = true;
    }
    if (!wm.getConfigPortalActive()) portalByUser = false;
    keepWifi();
    if (!online && WiFi.status() == WL_CONNECTED && !wm.getConfigPortalActive()) onConnected();
    if (online && WiFi.status() != WL_CONNECTED) {
        online = false;
        grok::end();
    }
    // The "signed in" check, in a task of its own: it waits its turn for HTTPS behind the calendar, whose download
    // after starting takes about 35 s, and the screen, touch and settings page stood still meanwhile.
    {
        static volatile bool checking = false, done = false;
        static volatile KeyState result = KeyState::Unknown;
        static String key;
        // On the glucose task (Background.h), not a task of its own: that needed 12 KB of internal RAM in one
        // piece, which after hours of running often wasn't there.
        if (keyCheckPending && online && !checking) {
            if (key != config.apiKey) key = config.apiKey;  // not copied again while it waits for the slot
            auto run = []() {
                result = checkKey(key);
                done = true;
            };
            if (background::post(run)) {
                keyCheckPending = false;
                checking = true;
            } else if (!background::available()) {  // no glucose task (no PSRAM): here, as a last resort
                keyCheckPending = false;
                result = checkKey(key);
                done = true;
            }  // else the update check is in the slot: again on the next pass
        }
        if (done) {
            done = checking = false;
            keyState = result;
            forceFull = true;
        }
    }

    handleTouch();
    // A tap on the clock reads out the BG and IOB from the recorded clips; another tap while it speaks stops it.
    if (gview::poll() == gview::Action::SpeakBg && showingGlucose && glu) {
        if (voice::speaking()) voice::stop();
        else if (!voice::sayGlucose(*glu)) Serial.println("[voice] not now: the speaker is busy, or the volume is 0");
    }
    applyBrightness();
    // Music. A conversation ducks it rather than stopping it, so it carries on at once afterwards (restarting the
    // stream means the bridge fetching and decoding the song again, about 15 s): half volume while Grok listens
    // (the echo canceller keeps it out of what is sent), held while Grok thinks and answers and during the BG
    // read-out, the stream left open. Alarms, drop-ins, announcements and notices stop it; chimes play over it.
    {
        const bool convo = grok::active();
        const grok::State gs = grok::state();
        audio::setMusicGain(convo ? MUSIC_DUCK_PCT : 100);
        audio::holdMusic((convo && (gs == grok::State::Thinking || gs == grok::State::Speaking)) || voice::speaking());
        music::loop(!intercomBusy() && !assistant::ringing() && gs != grok::State::Error &&
                    (int32_t)(noticeUntil - millis()) <= 0);
    }
    assistant::loop();
    intercom::loop(onMainScreen() && !grok::active(), !config.muted);
    {
        const String n = intercom::takeNotice();
        if (n.length()) showNotice(n);
    }
    // "Hey Grok": if other units heard it too, the one that heard it best answers (about 0.3 s to agree).
    static bool wakeWaiting = false;
    if (wake::heard() && !intercomBusy()) {
        const bool ringing = assistant::ringing();
        intercom::claimWake(wake::heardSnr(), wake::heardConfidence(), wake::lastHeardMs(), ringing);
        if (ringing) assistant::dismiss();  // "Hey Grok" stops the alarm, and the others leave it to us
        else wakeWaiting = true;
    }
    if (wakeWaiting) {
        const intercom::Claim c = intercom::wakeClaim();
        if (c != intercom::Claim::Pending) {
            wakeWaiting = false;
            if (c == intercom::Claim::Won && onMainScreen() && !grok::active() && !intercomBusy()) talk();
        }
    }
    // A reminder or meeting that is due: Grok says it, or the alarm rings if it can't.
    String prompt, shown;
    if (!grok::active() && !audio::playing() && !intercomBusy() && assistant::takeAnnouncement(prompt, shown)) {
        Serial.printf("[assistant] announcing: %s\n", shown.c_str());
        if (canTalk() && onMainScreen()) {
            if (config.chimes) audio::chime(audio::Chime::Attention);
            talk(prompt);
        } else {
            assistant::ringFor(shown);
        }
    }
    if (glu) glucose::take(*glu, gluSeen);  // new glucose data, if the feed has any
    // Firmware updates: a new version keeps itself once it is online and has fetched the glucose (when a link is
    // set); an automatic update installs only when nothing is going on.
    firmware::loop(online && (!glucose::configured() || (glu && glu->haveResult)),
                   online && !grok::active() && !music::active() && !intercomBusy() && !assistant::ringing() &&
                       !audio::playing() && !voice::speaking() && !wm.getConfigPortalActive(),
                   showUpdate);
    render();
}
