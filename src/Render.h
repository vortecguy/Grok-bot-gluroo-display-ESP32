// Draws every screen into a 480x320 Adafruit_GFX canvas. Only talks to Adafruit_GFX, so the host
// preview renders exactly what the device shows. Layout adapted from GlucoCube's 240x240 Render.cpp.
#pragma once

#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

#include "Basal.h"
#include "Glucose.h"
#include "Treatments.h"

enum class ScreenMode : uint8_t {
    Setup,       // no WiFi or Gluroo link configured: show how to reach the setup page
    Connecting,  // joining WiFi
    Waiting,     // online, no reading yet
    Glucose,     // normal display
    Error,       // a problem the user has to fix (bad token, ...)
};

enum class View : uint8_t { ValueAndGraph, LargeValue };

enum class HistoryState : uint8_t { Ready, Loading, Failed };

// Where the tappable parts of the last frame were drawn (landscape pixels); empty boxes when not shown.
struct HitBox {
    int16_t x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    HitBox() {}
    HitBox(int16_t a, int16_t b, int16_t c, int16_t d) : x0(a), y0(b), x1(c), y1(d) {}
    bool contains(int16_t x, int16_t y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};
struct HitAreas {
    HitBox value;    // the BG value at the top left
    HitBox carbs;    // COB half of the pill
    HitBox insulin;  // IOB half of the pill
    HitBox graph;
    HitBox now;      // the NOW button while looking back
    HitBox clock;
    HitBox mic;      // the microphone left of the clock: opens Grok
};

// Gray: Grok can be asked; green: "Hey Grok" was just heard; red with a line through it: muted.
enum class Mic : uint8_t { Off, Listening, Heard, Muted };

struct ScreenState {
    ScreenMode mode = ScreenMode::Connecting;
    View view = View::ValueAndGraph;
    const ReadingBuffer* readings = nullptr;
    const TreatmentBuffer* treatments = nullptr;  // set when boluses, carbs and IOB are shown
    const BasalBuffer* basals = nullptr;          // delivered basal rates (step line)
    int iobMinutes = 300;                         // for the estimate when Gluroo sends no IOB
    bool haveOnBoard = false;                     // iobCenti/cobGrams came from Gluroo
    int iobCenti = 0;
    int cobGrams = -1;                            // -1 = unknown
    int carbMinutes = 300;   // active carbs absorb over this (bell curve)
    int carbPeakMin = 60;   // fastest absorption this long after eating
    int isf = 0;             // mg/dL per unit; 0 = no estimated BG
    int carbRatio = 0;       // grams per unit
    bool insulinCurve = true;  // graph: effective insulin activity bell (u/hr x carb ratio, same scale as carbs)
    int insulinDiaMin = 240;    // insulin action time for the bell
    int insulinPeakMin = 75;
    const uint16_t* schedCenti = nullptr;  // scheduled basal, 48 half-hour slots (local), u/hr x 100
    int futureMinutes = 120;      // graph continues this far past now for the bells (0 = ends at now)
    bool predictCurve = false;
    bool netBell = false;       // graph: one carbs-minus-insulin bell around a zero line instead of two (mockup)  // graph: forecast BG over the future strip from carbs and insulin (mockup)
    bool carbRateCurve = true;  // graph: carb absorption speed (g/hr, bell); false = carbs left (g)
    bool estUnderClock = false;  // estimated BG under the clock (basal moves under the pill)
    int64_t windowSeconds = HISTORY_SECONDS;  // graph span: 6, 12 or 24 hours
    int64_t viewEnd = 0;   // graph ends here when looking back (UTC); 0 = live, ending at now
    // Data for a past window; null = the live buffers above.
    const ReadingBuffer* graphReadings = nullptr;
    const TreatmentBuffer* graphTreatments = nullptr;
    const BasalBuffer* graphBasals = nullptr;
    HistoryState history = HistoryState::Ready;
    bool showCarbs = true;    // carb bell on the graph
    bool showInsulin = true;  // insulin bell on the graph
    const char* infoLine1 = nullptr;  // set: the settings address in a box under the clock (tap the clock)
    const char* infoLine2 = nullptr;
    int32_t utcOffset = 0;                        // local time = UTC + this (seconds), for hour labels
    Limits limits;
    Units units = Units::MgDl;
    int64_t now = 0;        // UTC seconds
    bool clockValid = false;
    int hour = 0;           // local time
    int minute = 0;
    bool use24h = false;
    int warnMinutes = 10;   // after this the age turns orange
    int staleMinutes = 15;  // after this the value is struck through, insulin/carbs gray, "NO NEW BG" shown
    int hideMinutes = 60;   // after this the old value is not shown at all ("---")
    bool onBoardStale = false;  // Gluroo's IOB could not be refreshed for a while
    Mic mic = Mic::Off;          // microphone icon left of the clock
    bool fetchProblem = false;  // the last Gluroo fetch failed (a small orange dot in the top bar)
    const char* title = "";
    const char* line1 = "";
    const char* line2 = "";
    const char* line3 = "";
};

void renderScreen(GFXcanvas16& gfx, U8G2_FOR_ADAFRUIT_GFX& u8, const ScreenState& s);
const HitAreas& lastHitAreas();

// The latest BG as a small badge (value, trend arrow, age) for another screen, by the same colour and staleness
// rules as the glucose screen, in the box x..x+w-1, y..y+BADGE_H-1. Draws nothing without a reading.
constexpr int16_t BADGE_H = 96;
void drawBgBadge(GFXcanvas16& gfx, U8G2_FOR_ADAFRUIT_GFX& u8, const ScreenState& s, int16_t x, int16_t y, int16_t w);
// Changes whenever the badge would look different (a new reading, the age's minute, a staleness step).
uint32_t badgeKey(const ScreenState& s);
