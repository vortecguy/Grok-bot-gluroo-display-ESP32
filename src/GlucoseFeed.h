// Glucose data from the Gluroo Global Connect link, fetched in its own task with gluroo-display's schedule: just
// after each expected reading, treatments and IOB with new readings or every 5 minutes, the whole window every
// 30 minutes. No fetch starts during a Grok conversation (it catches up when the conversation ends); the screen
// shows the reading's age, so a skipped fetch is never hidden.
#pragma once

#include <Arduino.h>

#include "Basal.h"
#include "Glucose.h"
#include "Gluroo.h"
#include "Treatments.h"

namespace glucose {

// What the screen draws from. The main loop keeps its own copy (take()), so drawing never races the fetch.
struct Data {
    ReadingBuffer readings;
    TreatmentBuffer treatments;
    BasalBuffer basals;
    int onBoardIob = gluroo::NO_VALUE;  // Gluroo's own IOB (units x 100) and COB (g)
    int onBoardCob = gluroo::NO_VALUE;
    uint32_t onBoardMs = 0;             // millis() when IOB/COB was fetched (it carries no timestamp)
    bool haveTreatments = false;
    bool haveResult = false;            // a fetch has finished since the source was set
    gluroo::Result result = gluroo::Result::Ok;
    bool tokenRejected = false;         // polling stops until the settings change
    int64_t entriesWindow = 0;          // seconds the last full readings fetch covered
};

// An older window, for looking back through the graph.
struct History {
    ReadingBuffer readings;
    TreatmentBuffer treatments;
    BasalBuffer basals;
    int64_t end = 0, window = 0;  // the window ending at end (UTC), window seconds long
    bool ok = false;              // false: that window couldn't be fetched
};

void begin();
// From the settings. sourceChanged: the URL or token changed, so the data fetched so far is dropped.
void configure(const String& url, const String& token, bool treatments, bool sourceChanged);
void setWindowHours(uint8_t hours);  // the graph's window (6, 12 or 24); a larger one is fetched at once
void fetchSoon();
bool configured();

// Copies the data into out when it has changed since *seen (a version number the caller keeps). True if copied.
bool take(Data& out, uint32_t& seen);
String status();  // what the last fetch did, for the log and the settings page

// Looking back: fetch the window ending at end (UTC) and window seconds long, once (0 = nothing wanted). The
// result arrives through takeHistory(); ask again to retry a failed window.
void requestHistory(int64_t end, int64_t window);
bool takeHistory(History& out, uint32_t& seen);

// "0:00=2.2,6:30=1.8,12:00=2.2" -> 48 half-hour slots (units/hour x 100). False when nothing parses.
bool parseSchedule(const String& text, uint16_t* slots);

}  // namespace glucose
