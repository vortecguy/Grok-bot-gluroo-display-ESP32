// User settings, kept in NVS (Preferences). WiFi credentials are kept by WiFiManager/the WiFi stack.
#pragma once

#include <Arduino.h>

#include "Glucose.h"

struct Config {
    String apiKey;                 // xAI API key (console.x.ai); empty = not signed in
    String agentName = "Grok";     // shown on the screen and used in Grok's instructions
    String voice = "ara";          // Grok voice id (ara, eve, rex, sal, leo, ...)
    String persona;                // extra instructions appended to the built-in ones
    String location;               // e.g. "Dallas, Texas": for weather and anything local
    String timezone = "CST6CDT,M3.2.0,M11.1.0";  // POSIX TZ, default US Central
    bool use24h = false;
    uint8_t volume = 70;           // speaker, percent
    uint8_t brightness = 80;       // percent
    uint8_t followUpSec = 16;       // discussion mode: keep listening this long after Grok answers
    bool muted = false;            // microphone off (red icon)
    bool wakeWord = true;          // listen for "Hey Grok" (otherwise tap the agent to talk)
    bool chimes = true;            // short tones when listening starts and ends
    bool captions = true;          // show what Grok says on the screen
    bool webSearch = true;         // let Grok search the web and X while answering
    bool flip = false;             // turn the picture 180 degrees
    String calendarUrl;            // Google Calendar "secret address in iCal format"; empty = no calendar
    uint8_t meetingLeadMin = 5;    // announce meetings this many minutes before they start (0 = off)
    String tuyaRegion = "ue";      // Tuya data center: ue (Eastern America), us (Western America), eu, we, in, sg, cn
    String tuyaId;                 // Tuya cloud project Access ID
    String tuyaSecret;             // and Access Secret
    String haUrl;                  // Home Assistant, e.g. http://homeassistant.local:8123; empty = none
    String haToken;                // Home Assistant long-lived access token
    String deviceName;             // for drop-in and announcements ("Kitchen"); empty = "Grok Bot" + id
    String houseCode;              // shared by the Grok Bots of one home; empty = drop-in and announcements off
    bool allowDropIn = true;       // others may drop in on this device
    String musicUrl;               // YouTube Music bridge on the home cluster, e.g. http://10.0.0.20:30480; empty = none
    String musicToken;             // this device's token for the bridge (grokbot_speaker: bridge/tools/new_device.py)

    // Glucose (from gluroo-display). Shared with the above: timezone, use24h, brightness, flip; the microphone is
    // Grok's (wakeWord / muted).
    String url;     // Gluroo Global Connect URL, e.g. https://abc123.ns.gluroo.com (a ?token=... is accepted)
    String token;   // access token (optional when it is in the URL)
    Units units = Units::MgDl;
    Limits limits;  // low/high drive the colours and the green band
    uint8_t nightBrightness = 15;  // percent, 0 = backlight off
    uint8_t nightStart = 22;       // hour; nightStart == nightEnd turns dimming off
    uint8_t nightEnd = 6;
    bool treatments = true;        // boluses, carbs and IOB
    uint16_t iobMinutes = 300;     // insulin action time for IOB
    uint16_t carbMinutes = 300;    // active carbs absorb linearly over this
    uint16_t isf = 35;             // correction factor, mg/dL per unit (0 = hide the estimated BG)
    uint16_t carbRatio = 5;        // grams per unit
    uint16_t carbPeakMin = 60;     // carbs absorb fastest this long after eating
    uint16_t insulinDiaMin = 240;  // the insulin bell on the graph
    uint16_t insulinPeakMin = 75;
    // Scheduled basal (local time), for the effective-insulin bell and the dashed line. Pump profile.
    String basalSchedule = "0:00=2.2,6:30=1.8,12:00=2.2,17:00=2.2,22:00=2.1";
    bool futureStrip = true;       // graph continues 2 hours past now for the bells
    bool forecast = true;          // forecast BG line in the future strip; "est." comes from it
    uint8_t staleMinutes = 15;     // BG older than this is shown as stale ("NO NEW BG")
    uint8_t view = 0;              // last view chosen by tapping
    uint8_t graphHours = 6;        // graph window: 6, 12 or 24 (tap the graph)
    bool showCarbs = true;         // carb bell on the graph (tap AC)
    bool showInsulin = true;       // insulin bell on the graph (tap IOB)
    uint16_t historyIdleSec = 60;  // looking back returns to now after this long untouched

    bool hasKey() const { return apiKey.length() > 0; }
    bool hasSource() const { return url.length() > 0; }
    void load();
    void save() const;
};

extern Config config;
