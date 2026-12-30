// Screens for the 480x320 landscape panel. The main view follows the Gluroo app's chart: BG dots
// coloured by range on a fixed 40-400 scale with labels on the right, the target band, delivered basal
// as a step line, boluses as bars from the bottom, carbs in yellow, and clock-hour labels.
#include "Render.h"

#include <math.h>

namespace {

constexpr int16_t W = 480;
constexpr int16_t H = 320;

// RGB565, matched to the Gluroo app's colours.
constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t WHITE = 0xFFFF;
constexpr uint16_t GRAY = 0x8410;
constexpr uint16_t DIM = 0x4208;
constexpr uint16_t FAINT = 0x2104;
constexpr uint16_t BG_HIGH = 0xF509;      // #F6A04D orange
constexpr uint16_t BG_IN_RANGE = 0x4E11;  // #4CC38A green
constexpr uint16_t BG_LOW = 0xE289;       // #E5534B red
constexpr uint16_t BAND = 0x1163;         // #162C1E dark green target band
constexpr uint16_t BASAL = 0x3311;        // #34628C basal step line
constexpr uint16_t BOLUS = 0x4416;        // #4682B4 bolus bars
constexpr uint16_t BOLUS_TEXT = 0x7DBC;   // #78B4E6 bolus labels, IOB
constexpr uint16_t CARBS = 0xEB54;        // #E86AA0 pink: carbs, active carbs
constexpr uint16_t NOTICE = 0xFE05;       // #FBC02D yellow: hints on message screens
constexpr uint16_t CARBS_FILL = 0x48E6;   // #4A1F33 dark pink: the carbs-on-board area
constexpr uint16_t CARB_GAP = 0xFA74;     // #FF4FA0 hot pink: carbs outpacing insulin
constexpr uint16_t PILL_INSULIN = 0xAEBD; // #ADD8E6 light blue pill
constexpr uint16_t PILL_TEXT = 0x10A2;    // #151515

// Main view layout.
constexpr int16_t CHART_TOP = 106;
constexpr int16_t CHART_BOTTOM = 296;
constexpr int16_t PLOT_LEFT = 36;  // the carb scale sits left of this
constexpr int16_t PLOT_RIGHT = 436;   // y labels sit to the right of this
constexpr int CHART_LO = 40;
constexpr int CHART_HI = 400;
constexpr int16_t CARB_AREA_H = 80;  // carbs on board: 0-100 g in the bottom 80 px of the chart
constexpr int CARB_AREA_MAX = 100;
constexpr int16_t NOW_BUTTON_W = 52;  // bottom right while looking back
constexpr int16_t NOW_BUTTON_H = 22;

uint16_t bgColor(int mgdl, const Limits& l) {
    if (mgdl < l.low) return BG_LOW;
    if (mgdl > l.high) return BG_HIGH;
    return BG_IN_RANGE;
}

#ifndef LABEL_PAD
#define LABEL_PAD 3  // black margin around labels on the graph, in pixels
#endif

struct Painter {
    GFXcanvas16& g;
    U8G2_FOR_ADAFRUIT_GFX& u8;

    int16_t textWidth(const uint8_t* font, const char* s) {
        u8.setFont(font);
        return u8.getUTF8Width(s);
    }
    // `box`: clear a black box LABEL_PAD larger than the text first, so lines and bars under it do not show through.
    void text(const uint8_t* font, int16_t x, int16_t baseline, const char* s, uint16_t c, bool box = false) {
        u8.setFont(font);
        if (box) {
            const int16_t asc = u8.getFontAscent(), desc = u8.getFontDescent();
            g.fillRect(x - LABEL_PAD, baseline - asc - LABEL_PAD, u8.getUTF8Width(s) + 2 * LABEL_PAD, asc - desc + 2 * LABEL_PAD, BLACK);
        }
        u8.setFontMode(1);  // setFont() turns transparency off whenever the font changes
        u8.setForegroundColor(c);
        u8.setCursor(x, baseline);
        u8.print(s);
    }
    void textCentered(const uint8_t* font, int16_t cx, int16_t baseline, const char* s, uint16_t c, bool box = false) {
        text(font, cx - textWidth(font, s) / 2, baseline, s, c, box);
    }
    void textRight(const uint8_t* font, int16_t right, int16_t baseline, const char* s, uint16_t c, bool box = false) {
        text(font, right - textWidth(font, s), baseline, s, c, box);
    }
    // Text drawn at `scale` times its size; the fonts have no anti-aliasing, so doubling stays sharp.
    int16_t scaledWidth(const uint8_t* font, const char* s, int scale) { return textWidth(font, s) * scale; }
    void textScaled(const uint8_t* font, int16_t x, int16_t baseline, const char* s, uint16_t c, int scale) {
        u8.setFont(font);
        const int16_t asc = u8.getFontAscent(), desc = u8.getFontDescent();
        const int16_t w = u8.getUTF8Width(s) + 2, h = asc - desc + 2;
        GFXcanvas1 mask(w, h);
        if (mask.getBuffer() == nullptr) return;
        U8G2_FOR_ADAFRUIT_GFX m;
        m.begin(mask);
        m.setFont(font);
        m.setFontMode(1);
        m.setForegroundColor(1);
        m.setCursor(0, asc);
        m.print(s);
        for (int16_t yy = 0; yy < h; yy++) {
            for (int16_t xx = 0; xx < w; xx++) {
                if (mask.getPixel(xx, yy)) g.fillRect(x + xx * scale, baseline + (yy - asc) * scale, scale, scale, c);
            }
        }
    }
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c) {
        g.fillTriangle(lroundf(x0), lroundf(y0), lroundf(x1), lroundf(y1), lroundf(x2), lroundf(y2), c);
    }
};

float trendAngle(Trend t) {
    switch (t) {
        case Trend::DoubleUp:
        case Trend::SingleUp:
            return -90;
        case Trend::FortyFiveUp:
            return -45;
        case Trend::Flat:
            return 0;
        case Trend::FortyFiveDown:
            return 45;
        case Trend::SingleDown:
        case Trend::DoubleDown:
            return 90;
        default:
            return NAN;
    }
}

void arrow(Painter& p, float cx, float cy, float len, float deg, uint16_t c) {
    const float a = deg * (float)M_PI / 180.0f;
    const float dx = cosf(a), dy = sinf(a);
    const float px = -dy, py = dx;
    const float head = len * 0.5f, headHalf = len * 0.36f, shaftHalf = len * 0.12f;
    const float tipX = cx + dx * len / 2, tipY = cy + dy * len / 2;
    const float tailX = cx - dx * len / 2, tailY = cy - dy * len / 2;
    const float neckX = tipX - dx * head, neckY = tipY - dy * head;
    p.triangle(tailX + px * shaftHalf, tailY + py * shaftHalf, tailX - px * shaftHalf, tailY - py * shaftHalf,
               neckX + px * shaftHalf, neckY + py * shaftHalf, c);
    p.triangle(tailX - px * shaftHalf, tailY - py * shaftHalf, neckX - px * shaftHalf, neckY - py * shaftHalf,
               neckX + px * shaftHalf, neckY + py * shaftHalf, c);
    p.triangle(tipX, tipY, neckX + px * headHalf, neckY + py * headHalf, neckX - px * headHalf, neckY - py * headHalf, c);
}

bool doubled(Trend t) { return t == Trend::DoubleUp || t == Trend::DoubleDown; }
int16_t arrowsWidth(Trend t, float len) { return (int16_t)(doubled(t) ? len * 1.84f : len); }

void trendArrows(Painter& p, float cx, float cy, float len, Trend t, uint16_t c) {
    const float deg = trendAngle(t);
    if (isnan(deg)) return;
    if (doubled(t)) {
        const float gap = len * 0.42f;
        arrow(p, cx - gap, cy, len, deg, c);
        arrow(p, cx + gap, cy, len, deg, c);
    } else {
        arrow(p, cx, cy, len, deg, c);
    }
}

void formatClock(const ScreenState& s, char* out, size_t len) {
    if (!s.clockValid) {
        snprintf(out, len, "--:--");
    } else if (s.use24h) {
        snprintf(out, len, "%02d:%02d", s.hour, s.minute);
    } else {
        const int h = s.hour % 12 == 0 ? 12 : s.hour % 12;
        snprintf(out, len, "%d:%02d %s", h, s.minute, s.hour < 12 ? "AM" : "PM");
    }
}

int ageMinutes(const ScreenState& s) {
    if (!s.clockValid || s.readings == nullptr || s.readings->empty()) return -1;
    const int64_t age = s.now - s.readings->latest().epoch;
    return age < 0 ? 0 : (int)(age / 60);
}

// Gluroo style: "8m", "2h".
void formatAgeShort(int minutes, char* out, size_t len) {
    if (minutes < 0) {
        snprintf(out, len, " ");
    } else if (minutes < 60) {
        snprintf(out, len, "%dm", minutes);
    } else {
        snprintf(out, len, "%dh", minutes / 60);
    }
}

// Units as Gluroo labels them: "3", "1.1", "0.8".
void formatUnits(int centi, char* out, size_t len, bool withU) {
    const int tenths = (int)lroundf(centi / 10.0f);
    const int a = tenths < 0 ? -tenths : tenths;
    if (a % 10 == 0 && !withU) {
        snprintf(out, len, "%s%d", tenths < 0 ? "-" : "", a / 10);
    } else {
        snprintf(out, len, "%s%d.%d%s", tenths < 0 ? "-" : "", a / 10, a % 10, withU ? "u" : "");
    }
}

int iobNow(const ScreenState& s) {
    if (s.haveOnBoard) return s.iobCenti;
    if (s.treatments != nullptr) return iobCenti(*s.treatments, s.now, s.iobMinutes);
    return 0;
}

// The last delivered basal rate reported in the past 6 hours, and its age in minutes. Pump data reaches
// Gluroo in batches, so the latest rate is often an hour old; the app shows it anyway.
int scheduledCenti(const ScreenState& s, int64_t utc);

// Minutes since the pump data (delivered basal) last covered, or -1 when there is no basal data to judge by.
// Control-IQ sends a rate about every 5 minutes, but it reaches Gluroo in batches that can run an hour late;
// until then the insulin it gave is missing, so a forecast or estimate from it would be wrong.
int pumpDataAgeMin(const ScreenState& s) {
    if (s.basals == nullptr || s.basals->empty()) return -1;
    const BasalRate& b = s.basals->latest();
    const int64_t covered = b.ends() > b.epoch ? b.ends() : b.epoch;
    return s.now > covered ? (int)((s.now - covered) / 60) : 0;
}

// Pump data this far behind means no forecast line and no "est.".
constexpr int PUMP_BEHIND_MIN = 20;
bool pumpBehind(const ScreenState& s) { return pumpDataAgeMin(s) > PUMP_BEHIND_MIN; }

bool currentBasal(const ScreenState& s, int& centi, int& ageMin) {
    if (s.basals == nullptr || s.basals->empty()) return false;
    const BasalRate& b = s.basals->latest();
    if (s.now - b.epoch > 6 * 3600) return false;
    centi = b.centi;
    ageMin = s.now > b.epoch ? (int)((s.now - b.epoch) / 60) : 0;
    if (b.ends() && b.ends() <= s.now && s.schedCenti != nullptr) {  // ran out: back on the schedule
        centi = scheduledCenti(s, b.ends());
        ageMin = (int)((s.now - b.ends()) / 60);
    }
    return true;
}

int16_t chartY(int mgdl) {
    if (mgdl < CHART_LO) mgdl = CHART_LO;
    if (mgdl > CHART_HI) mgdl = CHART_HI;
    return CHART_BOTTOM - (int32_t)(mgdl - CHART_LO) * (CHART_BOTTOM - CHART_TOP) / (CHART_HI - CHART_LO);
}

HitAreas hits;

// The graph spans windowSeconds up to its end (now, or viewEnd when looking back), plus futureMinutes
// after now when live.
bool live(const ScreenState& s) { return s.viewEnd == 0; }
int64_t graphEnd(const ScreenState& s) { return live(s) ? s.now : s.viewEnd; }
int64_t graphStart(const ScreenState& s) { return graphEnd(s) - s.windowSeconds; }
int futureMin(const ScreenState& s) { return live(s) ? s.futureMinutes : 0; }
const ReadingBuffer& gReadings(const ScreenState& s) { return s.graphReadings ? *s.graphReadings : *s.readings; }
const TreatmentBuffer* gTreatments(const ScreenState& s) { return live(s) ? s.treatments : (s.treatments ? s.graphTreatments : nullptr); }
const BasalBuffer* gBasals(const ScreenState& s) { return live(s) ? s.basals : (s.basals ? s.graphBasals : nullptr); }
bool inWindow(const ScreenState& s, int64_t epoch) { return epoch >= graphStart(s) && epoch <= graphEnd(s); }

float pxPerSecond(const ScreenState& s) {
    return (float)(PLOT_RIGHT - PLOT_LEFT) / (s.windowSeconds + futureMin(s) * 60);
}
int16_t nowX(const ScreenState& s) { return PLOT_RIGHT - (int16_t)lroundf(futureMin(s) * 60 * pxPerSecond(s)); }
int16_t timeX(const ScreenState& s, int64_t epoch) {
    return nowX(s) - (int16_t)lroundf((graphEnd(s) - epoch) * pxPerSecond(s));
}
int64_t xTime(const ScreenState& s, int16_t x) { return graphEnd(s) + (int64_t)lroundf((x - nowX(s)) / pxPerSecond(s)); }

int activeCarbs(const ScreenState& s) {
    if (s.treatments == nullptr) return -1;
    return carbsOnBoard(*s.treatments, s.now, s.carbMinutes, s.carbPeakMin);
}

// BG once the insulin and carbs on board have acted: BG - IOB x CF + COB x CF / CR. False when the
// factors are not set or the reading is too old to project from.
float forecastAt(const ScreenState& s, int64_t until);
float netRate(const ScreenState& s, int64_t t, float iobScale);
int64_t activeUntil(const ScreenState& s);

// The time "est." is for: the end of the forecast line when it is drawn, else when everything has acted.
int64_t estUntil(const ScreenState& s) {
    if (s.predictCurve && futureMin(s) > 0) return s.now + (int64_t)futureMin(s) * 60;
    return activeUntil(s);
}

bool estimatedBg(const ScreenState& s, int& mgdl) {
    if (pumpBehind(s)) return false;  // insulin the pump gave is not here yet
    if (s.isf <= 0 || s.carbRatio <= 0 || (s.treatments == nullptr && !s.haveOnBoard)) return false;
    if (s.predictCurve && s.treatments != nullptr && !s.readings->empty()) {
        // With the forecast on, "est." is the value where the drawn line ends (now + the future strip), so
        // the two always agree. Without the strip there is no line: project until everything has acted.
        int64_t until = estUntil(s);
        if (until < s.now) until = s.now;
        mgdl = (int)lroundf(forecastAt(s, until));
        if (mgdl < 39) mgdl = 39;
        if (mgdl > 401) mgdl = 401;
        return true;
    }
    const int ac = activeCarbs(s);
    const float est = s.readings->latest().mgdl - iobNow(s) / 100.0f * s.isf +
                      (ac > 0 ? ac : 0) * (float)s.isf / s.carbRatio;
    mgdl = (int)lroundf(est);
    if (mgdl < 39) mgdl = 39;
    if (mgdl > 401) mgdl = 401;
    return true;
}

// When the active boluses and carbs will have finished: the latest of each bolus + insulin action time and
// each carb entry + absorption time still in the future. 0 when nothing is active.
int64_t activeUntil(const ScreenState& s) {
    if (s.treatments == nullptr) return 0;
    int64_t until = 0;
    for (size_t i = 0; i < s.treatments->size(); i++) {
        const Treatment& t = (*s.treatments)[i];
        if (t.insulinCenti) {
            const int64_t end = t.epoch + (int64_t)s.iobMinutes * 60;
            if (end > until) until = end;
        }
        if (t.carbs) {
            const int64_t end = t.epoch + (int64_t)s.carbMinutes * 60;
            if (end > until) until = end;
        }
    }
    return until > s.now ? until : 0;
}

// "5:10p" / "17:10"
void formatShortTime(const ScreenState& s, int64_t utc, char* out, size_t len) {
    const int64_t local = utc + s.utcOffset;
    const int mins = (int)(((local % 86400) + 86400) % 86400 / 60);
    const int h = mins / 60, m = mins % 60;
    if (s.use24h) {
        snprintf(out, len, "%02d:%02d", h, m);
    } else {
        snprintf(out, len, "%d:%02d%s", h % 12 == 0 ? 12 : h % 12, m, h < 12 ? "a" : "p");
    }
}

// "23 min", "1h 05m"
void formatGap(int minutes, char* out, size_t len) {
    if (minutes < 60) {
        snprintf(out, len, "%d min", minutes);
    } else {
        snprintf(out, len, "%dh %02dm", minutes / 60, minutes % 60);
    }
}

// Header. Left: value, arrow, change and age. Centre: the active carbs | insulin on board pill with the
// estimated BG under it. Right: the clock and the current basal.
void drawHeader(Painter& p, const ScreenState& s, bool stale) {
    const Reading& r = s.readings->latest();
    const int ageMin = ageMinutes(s);
    const bool hidden = ageMin >= s.hideMinutes;  // too old to show the number at all
    char value[8];
    formatGlucose(r.mgdl, s.units, value, sizeof value);
    const bool word = r.mgdl <= 39 || r.mgdl >= 401;
    const uint8_t* font = word ? u8g2_font_logisoso38_tr : u8g2_font_logisoso58_tn;
    if (hidden) {
        snprintf(value, sizeof value, "---");
        font = u8g2_font_logisoso38_tr;
    }
    const uint16_t color = stale ? GRAY : bgColor(r.mgdl, s.limits);
    p.text(font, 8, 68, value, color);
    const int16_t valueW = p.textWidth(font, value);
    if (stale && !hidden) p.g.fillRect(3, 36, valueW + 10, 5, BG_HIGH);
    int16_t leftEnd = 8 + valueW;
    if (!stale && !isnan(trendAngle(r.trend))) {
        const float len = doubled(r.trend) ? 24 : 34;
        const int16_t aw = arrowsWidth(r.trend, len);
        trendArrows(p, leftEnd + 8 + aw / 2, 40, len, r.trend, color);
        leftEnd += 8 + aw;
    }
    char delta[10], age[12], line[28];
    formatAgeShort(ageMinutes(s), age, sizeof age);
    if (!stale && formatDelta(*s.readings, s.units, delta, sizeof delta)) {
        snprintf(line, sizeof line, "%s   %s", delta, age);
    } else {
        snprintf(line, sizeof line, "%s", age);
    }
    p.text(u8g2_font_helvB14_tf, 10, 96, line, ageMin >= s.warnMinutes ? BG_HIGH : GRAY);
    hits.value = {0, 0, (int16_t)(leftEnd + 6), (int16_t)(CHART_TOP - 6)};

    // Clock: large digits, AM/PM beside them.
    char digits[8];
    const char* ampm = "";
    if (!s.clockValid) {
        snprintf(digits, sizeof digits, "--:--");
    } else if (s.use24h) {
        snprintf(digits, sizeof digits, "%02d:%02d", s.hour, s.minute);
    } else {
        snprintf(digits, sizeof digits, "%d:%02d", s.hour % 12 == 0 ? 12 : s.hour % 12, s.minute);
        ampm = s.hour < 12 ? "AM" : "PM";
    }
    int16_t right = W - 8;
    if (s.fetchProblem) {
        p.g.fillCircle(right - 5, 8, 5, BG_HIGH);
    }
    const int16_t ampmW = *ampm ? p.textWidth(u8g2_font_helvB14_tf, ampm) + 4 : 0;
    const int16_t clockW = p.textWidth(u8g2_font_logisoso38_tn, digits);
    const int16_t clockLeft = right - ampmW - clockW;
    p.text(u8g2_font_logisoso38_tn, clockLeft, 50, digits, WHITE);
    hits.clock = {(int16_t)(clockLeft - 6), 0, (int16_t)(W - 1), 62};
    // Microphone: a capsule on a stand. Gray: tap it (or say "Hey Grok") to ask Grok; green once heard; red and
    // crossed out while muted.
    const int16_t micW = s.mic == Mic::Off ? 0 : 20;
    if (micW) {
        const int16_t cx = clockLeft - 12;
        const uint16_t mc = s.mic == Mic::Heard ? BG_IN_RANGE : s.mic == Mic::Muted ? BG_LOW : GRAY;
        p.g.fillRoundRect(cx - 4, 16, 9, 16, 4, mc);
        p.g.drawCircleHelper(cx, 26, 8, 4 | 8, mc);
        p.g.drawCircleHelper(cx, 26, 7, 4 | 8, mc);
        p.g.fillRect(cx - 1, 34, 3, 7, mc);
        p.g.fillRect(cx - 5, 40, 11, 2, mc);
        if (s.mic == Mic::Muted) {
            for (int16_t d = -1; d <= 1; d++) p.g.drawLine(cx - 9 + d, 14, cx + 9 + d, 42, mc);
        }
        // Generous for a finger; it ends where the clock's tap area starts.
        hits.mic = {(int16_t)(cx - 22), 0, (int16_t)(clockLeft - 7), 62};
    }
    if (*ampm) p.text(u8g2_font_helvB14_tf, right - ampmW + 4, 50, ampm, WHITE);
    int basal = 0, basalAge = 0;
    char basalText[24] = "", basalAgeText[12] = "";
    if (currentBasal(s, basal, basalAge)) {
        snprintf(basalText, sizeof basalText, "Basal %d.%02du/hr", basal / 100, basal % 100);
        if (basalAge > 15) snprintf(basalAgeText, sizeof basalAgeText, "%dm", basalAge);
    }
    if (!s.estUnderClock && basalText[0] && s.infoLine1 == nullptr) {
        // Rate in blue; how old it is in gray when the pump data is behind.
        const int16_t aw = basalAgeText[0] ? p.textWidth(u8g2_font_helvR12_tf, basalAgeText) + 6 : 0;
        // Just under the clock, clear of the estimate row.
        if (aw) p.textRight(u8g2_font_helvR12_tf, right, 74, basalAgeText, GRAY);
        p.textRight(u8g2_font_helvR14_tf, right - aw, 74, basalText, BOLUS_TEXT);
    }

    // Centre: COB | IOB pill, estimated BG below.
    if (!s.clockValid || (s.treatments == nullptr && !s.haveOnBoard)) return;
    char carbs[12], ins[12];
    const int ac = activeCarbs(s);
    snprintf(carbs, sizeof carbs, ac >= 0 ? "%dg" : "-g", ac);
    formatUnits(iobNow(s), ins, sizeof ins, true);
    // Values only inside the pill; the COB and IOB labels sit above it. A smaller font when space is short.
    const int16_t room = clockLeft - micW - leftEnd - 20;
    const uint8_t* vf = u8g2_font_helvB24_tf;
    int16_t cw = p.textWidth(vf, carbs) + 22, iw = p.textWidth(vf, ins) + 22;
    if (cw + iw > room) {
        vf = u8g2_font_helvB18_tf;
        cw = p.textWidth(vf, carbs) + 18;
        iw = p.textWidth(vf, ins) + 18;
    }
    int16_t left = (leftEnd + clockLeft - micW) / 2 - (cw + iw) / 2;
    if (left < leftEnd + 10) left = leftEnd + 10;
    const int16_t top = 18, h = 38;
    // Gray when the data behind it is old: never show insulin and carbs as if they were current.
    const bool grayed = stale || s.onBoardStale;
    const uint16_t carbFill = grayed ? DIM : CARBS, insFill = grayed ? DIM : PILL_INSULIN;
    const uint16_t pillText = grayed ? GRAY : PILL_TEXT;
    p.g.fillRoundRect(left, top, cw + iw, h, 8, insFill);
    p.g.fillRoundRect(left, top, cw + 8, h, 8, carbFill);
    p.g.fillRect(left + cw, top, 8, h, insFill);
    if (grayed) p.g.drawFastVLine(left + cw, top + 4, h - 8, BLACK);
    // A half whose bell is hidden on the graph is drawn hollow: outline and coloured text.
    if (!s.showCarbs) p.g.fillRect(left + 3, top + 3, cw - 4, h - 6, BLACK);
    if (!s.showInsulin) p.g.fillRect(left + cw + 1, top + 3, iw - 4, h - 6, BLACK);
    p.textCentered(vf, left + cw / 2, top + 29, carbs, s.showCarbs ? pillText : carbFill);
    p.textCentered(vf, left + cw + iw / 2, top + 29, ins, s.showInsulin ? pillText : insFill);
    hits.carbs = {(int16_t)(left - 6), 0, (int16_t)(left + cw), (int16_t)(top + h + 8)};
    hits.insulin = {(int16_t)(left + cw + 1), 0, (int16_t)(left + cw + iw + 6), (int16_t)(top + h + 8)};
    p.textCentered(u8g2_font_helvB10_tf, left + cw / 2, top - 4, "COB", grayed ? GRAY : CARBS);
    p.textCentered(u8g2_font_helvB10_tf, left + cw + iw / 2, top - 4, "IOB", grayed ? GRAY : PILL_INSULIN);

    if (stale) {  // in place of the estimate
        char gap[16], banner[32];
        formatGap(ageMin, gap, sizeof gap);
        snprintf(banner, sizeof banner, "NO NEW BG  %s", gap);
        p.textCentered(u8g2_font_helvB18_tf, left + (cw + iw) / 2, 94, banner, BG_HIGH);
    }

    if (!stale && s.onBoardStale) {  // the estimate needs current IOB
        p.textCentered(u8g2_font_helvR14_tf, left + (cw + iw) / 2, 92, "IOB not updated", GRAY);
    } else if (!stale && s.infoLine1 == nullptr && pumpBehind(s)) {  // no estimate until the pump catches up
        char gap[16], note[40];
        formatGap(pumpDataAgeMin(s), gap, sizeof gap);
        snprintf(note, sizeof note, "Pump data %s old", gap);
        p.textCentered(u8g2_font_helvR14_tf, left + (cw + iw) / 2, 92, note, GRAY);
    }
    int est = 0;
    if (!stale && !s.onBoardStale && s.infoLine1 == nullptr && estimatedBg(s, est)) {
        char v[8], when[12] = "";
        if (est <= 39) {
            snprintf(v, sizeof v, s.units == Units::MmolL ? "<2.2" : "<40");
        } else if (est >= 401) {
            snprintf(v, sizeof v, s.units == Units::MmolL ? ">22.2" : ">400");
        } else {
            formatGlucose(est, s.units, v, sizeof v);
        }
        const int64_t until = estUntil(s);
        if (until) {
            char t[10];
            formatShortTime(s, until, t, sizeof t);
            snprintf(when, sizeof when, " by %s", t);
        }
        const uint8_t* lf = u8g2_font_helvR14_tf;
        const uint8_t* vf = u8g2_font_helvB24_tf;
        const int16_t lw = p.textWidth(lf, "est.") + 6, ew = p.textWidth(vf, v), ww = p.textWidth(lf, when);
        const int16_t total = lw + ew + ww;
        const int16_t ex = s.estUnderClock ? right - total : left + (cw + iw) / 2 - total / 2;
        p.text(lf, ex, 94, "est.", GRAY);
        p.text(vf, ex + lw, 94, v, bgColor(est, s.limits));
        p.text(lf, ex + lw + ew, 94, when, GRAY);
    }
    if (s.estUnderClock && basalText[0]) {  // after the change and age on the left
        p.text(u8g2_font_helvR14_tf, 18 + p.textWidth(u8g2_font_helvB14_tf, line), 96, basalText, BOLUS_TEXT);
    }
}

// The settings address under the clock, over the basal and estimate rows while it shows.
void drawInfoBox(Painter& p, const ScreenState& s) {
    if (s.infoLine1 == nullptr) return;
    const uint8_t* f1 = u8g2_font_helvB14_tf;
    const uint8_t* f2 = u8g2_font_helvR12_tf;
    const char* l2 = s.infoLine2 ? s.infoLine2 : "";
    int16_t w = p.textWidth(f1, s.infoLine1);
    if (p.textWidth(f2, l2) > w) w = p.textWidth(f2, l2);
    w += 20;
    const int16_t x0 = W - 4 - w, y0 = 57, h = 44;
    p.g.fillRoundRect(x0, y0, w, h, 6, BLACK);
    p.g.drawRoundRect(x0, y0, w, h, 6, BG_IN_RANGE);
    p.textCentered(f1, x0 + w / 2, y0 + 20, s.infoLine1, WHITE);
    p.textCentered(f2, x0 + w / 2, y0 + 38, l2, GRAY);
}

void drawAxes(Painter& p, const ScreenState& s) {
    // Target band, then the horizontal lines and their labels on the right.
    const int16_t yHigh = chartY(s.limits.high), yLow = chartY(s.limits.low);
    p.g.fillRect(PLOT_LEFT, yHigh, PLOT_RIGHT - PLOT_LEFT, yLow - yHigh, BAND);
    const int marks[] = {CHART_LO, s.limits.low, s.limits.high, 250, CHART_HI};
    int16_t lastY = -100;
    for (int m : marks) {
        const int16_t y = chartY(m);
        if (lastY > -100 && lastY - y < 14) continue;  // too close to the previous label
        if (m == CHART_LO && !live(s)) {  // the NOW button sits there
            lastY = y;
            continue;
        }
        if (m != s.limits.low && m != s.limits.high) p.g.drawFastHLine(PLOT_LEFT, y, PLOT_RIGHT - PLOT_LEFT, FAINT);
        char lab[8];
        formatGlucose(m, s.units, lab, sizeof lab);
        if (m == CHART_HI) snprintf(lab, sizeof lab, s.units == Units::MmolL ? "22.2" : "400");
        p.text(u8g2_font_helvR10_tf, PLOT_RIGHT + 5, y + 5, lab, GRAY);
        lastY = y;
    }

    // Clock hours: faint vertical lines with "1p" / "13" labels under the chart; every 2 or 4 hours
    // on the longer windows.
    if (!s.clockValid) return;
    const int step = (int)(s.windowSeconds / (6 * 3600)) < 1 ? 1 : (int)(s.windowSeconds / (6 * 3600));
    const int64_t localEnd = graphEnd(s) + s.utcOffset;
    int64_t hourLocal = localEnd - (localEnd % 3600 + 3600) % 3600 + (int64_t)((futureMin(s) + 59) / 60) * 3600;
    for (; hourLocal > localEnd - s.windowSeconds; hourLocal -= 3600) {
        if (hourLocal - s.utcOffset > graphEnd(s) + futureMin(s) * 60) continue;
        if ((hourLocal / 3600) % 24 % step != 0) continue;
        const int64_t utc = hourLocal - s.utcOffset;
        const int16_t x = timeX(s, utc);
        if (x < PLOT_LEFT + 10) break;
        if (!live(s) && x > W - NOW_BUTTON_W - 18) continue;  // the label would run into the NOW button
        for (int16_t y = CHART_TOP; y < CHART_BOTTOM; y += 6) p.g.drawFastVLine(x, y, 3, FAINT);
        const int h = (int)((hourLocal / 3600) % 24);
        char lab[6];
        if (s.use24h) {
            snprintf(lab, sizeof lab, "%02d", h);
        } else {
            snprintf(lab, sizeof lab, "%d%s", h % 12 == 0 ? 12 : h % 12, h < 12 ? "a" : "p");
        }
        p.textCentered(u8g2_font_helvR12_tf, x, H - 6, lab, GRAY);
    }
}

// Carb absorption speed (g/hr) at `t`, from the change in carbs left over 10 minutes; or carbs left (g)
// when carbRateCurve is off.
float carbRate(const ScreenState& s, int64_t t);

float carbValue(const ScreenState& s, int64_t t) {
    const TreatmentBuffer& tb = *gTreatments(s);
    if (!s.carbRateCurve) return (float)carbsOnBoard(tb, t, s.carbMinutes, s.carbPeakMin);
    return carbRate(s, t);
}

// Carbs absorbed per hour around time t (g/h).
float carbRate(const ScreenState& s, int64_t t) {
    const TreatmentBuffer& tb = *gTreatments(s);
    float left0 = 0, left1 = 0;
    for (size_t i = 0; i < tb.size(); i++) {
        const Treatment& tr = tb[i];
        if (!tr.carbs) continue;
        left0 += tr.carbs * (tr.epoch > t - 300 ? 1.0f : insulinRemaining((t - 300 - tr.epoch) / 60.0f, (float)s.carbMinutes, (float)s.carbPeakMin));
        left1 += tr.carbs * (tr.epoch > t + 300 ? 1.0f : insulinRemaining((t + 300 - tr.epoch) / 60.0f, (float)s.carbMinutes, (float)s.carbPeakMin));
    }
    return (left0 - left1) * 6.0f;
}

float insulinActivity(const ScreenState& s, int64_t t);

// Carb and insulin bells for every graph column, computed once per frame, and the shared scale: 30 g/h,
// or the next of 40/60/80/120 so a big meal or bolus is never cut off.
struct Bells {
    float carb[W];
    float insulin[W];
    float maxV = 30;
};
Bells bells;

void computeBells(const ScreenState& s) {
    float top = 0;
    for (int16_t x = PLOT_LEFT; x <= PLOT_RIGHT; x++) {
        const int64_t t = xTime(s, x);
        bells.carb[x] = s.showCarbs && gTreatments(s) != nullptr ? carbValue(s, t) : 0;
        bells.insulin[x] = s.showInsulin && s.insulinCurve && s.carbRatio > 0 ? insulinActivity(s, t) * s.carbRatio : 0;
        if (bells.carb[x] > top) top = bells.carb[x];
        if (bells.insulin[x] > top) top = bells.insulin[x];
    }
    if (!s.carbRateCurve) {
        bells.maxV = CARB_AREA_MAX;
    } else {
        static const float steps[] = {30, 40, 60, 80, 120};  // halves stay whole: 15, 20, 30, 40, 60
        bells.maxV = steps[4];
        for (float v : steps) {
            if (top <= v) {
                bells.maxV = v;
                break;
            }
        }
    }
}

// Carbs on board over the window as a filled bell along the bottom, 0-100 g, scale on the left.
void drawCarbsOnBoard(Painter& p, const ScreenState& s) {
    if (gTreatments(s) == nullptr || (!s.showCarbs && !(s.showInsulin && s.insulinCurve))) return;
    int16_t prevTop = -1;
    bool any = false;
    const int16_t xNow = nowX(s);
    for (int16_t x = PLOT_LEFT; x <= PLOT_RIGHT; x++) {
        float v = bells.carb[x];
        const float maxV = bells.maxV;
        if (v > maxV) v = maxV;
        if (v < 0) v = 0;
        const int16_t h = (int16_t)lroundf(v * CARB_AREA_H / maxV);
        const int16_t top = CHART_BOTTOM - h;
        if (h > 0) {
            any = true;
            if (x <= xNow || x % 2 == 0) p.g.drawFastVLine(x, top, h, CARBS_FILL);  // stippled when projected
            // Outline: join to the previous column so steep edges stay closed.
            const int16_t a = prevTop < 0 ? top : (prevTop < top ? prevTop : top);
            const int16_t b = prevTop < 0 ? top : (prevTop < top ? top : prevTop);
            p.g.drawFastVLine(x, a, b - a + 1, CARBS);
        } else if (prevTop >= 0 && prevTop < CHART_BOTTOM) {
            p.g.drawFastVLine(x, prevTop, CHART_BOTTOM - prevTop, CARBS);
        }
        prevTop = h > 0 ? top : -1;
    }
    (void)any;
    // Gram scale on the left.
    // Gram scale in the left margin: ticks at the edge of the plot, values beside them.
    char hi[6], mid[6];
    snprintf(hi, sizeof hi, "%d", (int)bells.maxV);
    snprintf(mid, sizeof mid, "%d", (int)bells.maxV / 2);
    p.textRight(u8g2_font_helvR10_tf, PLOT_LEFT - 6, CHART_BOTTOM - CARB_AREA_H + 5, hi, CARBS, true);
    p.textRight(u8g2_font_helvR10_tf, PLOT_LEFT - 6, CHART_BOTTOM - CARB_AREA_H / 2 + 5, mid, CARBS, true);
    p.textRight(u8g2_font_helvR08_tf, PLOT_LEFT - 4, CHART_BOTTOM - 2, s.carbRateCurve ? "g/h" : "g", CARBS, true);
    // Ticks after the labels, so the labels' black boxes do not cut them short.
    p.g.drawFastHLine(PLOT_LEFT - 4, CHART_BOTTOM - CARB_AREA_H, 4, CARBS);
    p.g.drawFastHLine(PLOT_LEFT - 4, CHART_BOTTOM - CARB_AREA_H / 2, 4, CARBS);
}

int scheduledCenti(const ScreenState& s, int64_t utc) {
    if (s.schedCenti == nullptr) return -1;
    const int64_t local = utc + s.utcOffset;
    const int slot = (int)((((local % 86400) + 86400) % 86400) / 1800);
    return s.schedCenti[slot];
}

// Delivered basal rate (u/hr x 100) in effect at `t`, or -1 when unknown (before the first record or
// after now, where the schedule is assumed).
int deliveredCenti(const ScreenState& s, int64_t t) {
    const BasalBuffer* bp = gBasals(s);
    if (bp == nullptr || bp->empty() || t > s.now) return -1;
    const BasalBuffer& b = *bp;
    if (t < b[0].epoch) return -1;
    size_t lo = 0, hi = b.size();  // the last record at or before t
    while (hi - lo > 1) {
        const size_t mid = (lo + hi) / 2;
        if (b[mid].epoch <= t) lo = mid; else hi = mid;
    }
    if (b[lo].ends() && t >= b[lo].ends()) return scheduledCenti(s, t);  // ran out: the schedule again
    return b[lo].centi;
}

// Insulin acting at `t` (u/hr): boluses plus basal delivered above or below the schedule.
float insulinActivity(const ScreenState& s, int64_t t) {
    const float dia = (float)s.insulinDiaMin, peak = (float)s.insulinPeakMin;
    auto rate = [&](float m) {  // fraction of a dose acting per hour, m minutes after it
        if (m < 0 || m > dia) return 0.0f;
        return (insulinRemaining(m - 5, dia, peak) - insulinRemaining(m + 5, dia, peak)) * 6.0f;
    };
    float total = 0;
    if (gTreatments(s) != nullptr) {
        const TreatmentBuffer& tb = *gTreatments(s);
        for (size_t i = 0; i < tb.size(); i++) {
            const Treatment& tr = tb[i];
            if (tr.insulinCenti) total += tr.insulinCenti / 100.0f * rate((t - tr.epoch) / 60.0f);
        }
    }
    if (s.schedCenti != nullptr) {
        for (int k = 0; k < s.insulinDiaMin; k += 5) {  // 5-minute basal steps over the action time
            const int64_t tau = t - (int64_t)(k + 2.5f) * 60;
            const int d = deliveredCenti(s, tau);
            if (d < 0) continue;
            const float units = (d - scheduledCenti(s, tau)) / 100.0f * 5 / 60;
            total += units * rate(k + 2.5f);
        }
    }
    return total;
}

// Effective insulin activity as a light-blue line on the carb scale: u/hr x carb ratio = grams of carbs
// it covers per hour. Pink above blue = carbs outpacing insulin.
void drawInsulinCurve(Painter& p, const ScreenState& s) {
    if (!s.showInsulin || !s.insulinCurve || s.carbRatio <= 0) return;
    const float maxV = bells.maxV;
    const int16_t xNow = nowX(s);
    int16_t prevY = -1;
    for (int16_t x = PLOT_LEFT; x <= PLOT_RIGHT; x++) {
        float v = bells.insulin[x];
        if (v > maxV) v = maxV;
        if (v < 0) v = 0;
        const int16_t y = CHART_BOTTOM - (int16_t)lroundf(v * CARB_AREA_H / maxV);
        if (s.showCarbs && gTreatments(s) != nullptr && s.carbRateCurve) {  // carbs above insulin: highlight the gap
            float c = bells.carb[x];
            if (c > maxV) c = maxV;
            const int16_t yc = CHART_BOTTOM - (int16_t)lroundf((c < 0 ? 0 : c) * CARB_AREA_H / maxV);
            if (yc < y - 1 && (x <= xNow || x % 2 == 0)) p.g.drawFastVLine(x, yc + 1, y - yc - 1, CARB_GAP);
        }
        const bool dashOff = x > xNow && (x / 4) % 2 == 1;  // dashed when projected
        if (!dashOff && y < CHART_BOTTOM) {
            const int16_t a = prevY < 0 ? y : (prevY < y ? prevY : y);
            const int16_t b = prevY < 0 ? y : (prevY < y ? y : prevY);
            p.g.drawFastVLine(x, a - 1, b - a + 3, BOLUS_TEXT);
        }
        prevY = y < CHART_BOTTOM ? y : -1;
    }
}

// Carbs absorbed minus carbs covered by insulin acting, g/h, at time t. Positive pushes BG up.
float netRate(const ScreenState& s, int64_t t, float iobScale) {
    const float carbs = gTreatments(s) != nullptr ? carbRate(s, t) : 0;
    const float insulin = s.carbRatio > 0 ? insulinActivity(s, t) * s.carbRatio * (t > s.now ? iobScale : 1.0f) : 0;
    return carbs - insulin;
}

// One bell for carbs minus insulin, around a zero line halfway up the bell area: bright pink above (carbs
// outpacing insulin, BG pushed up), blue below (pushed down). Its running sum, times CF/CR, is the forecast line.
void drawNetBell(Painter& p, const ScreenState& s) {
    if (gTreatments(s) == nullptr || s.carbRatio <= 0) return;
    const float scale = 1.0f;  // the same insulin model as the blue line
    static float net[W];
    float top = 0;
    for (int16_t x = PLOT_LEFT; x <= PLOT_RIGHT; x++) {
        net[x] = netRate(s, xTime(s, x), scale);
        if (fabsf(net[x]) > top) top = fabsf(net[x]);
    }
    static const float steps[] = {20, 30, 40, 60, 80, 120};
    float maxV = steps[5];
    for (float v : steps) {
        if (top <= v) {
            maxV = v;
            break;
        }
    }
    const int16_t half = CARB_AREA_H / 2, zero = CHART_BOTTOM - half;
    const int16_t xNow = nowX(s);
    int16_t prevY = zero;
    for (int16_t x = PLOT_LEFT; x <= PLOT_RIGHT; x++) {
        float v = net[x];
        if (v > maxV) v = maxV;
        if (v < -maxV) v = -maxV;
        const int16_t h = (int16_t)lroundf(v * half / maxV);
        const int16_t y = zero - h;
        const bool fill = x <= xNow || x % 2 == 0;  // stippled when projected
        if (h > 0 && fill) p.g.drawFastVLine(x, y, h, CARB_GAP);  // bright pink: carbs outpacing insulin
        if (h < 0 && fill) p.g.drawFastVLine(x, zero + 1, -h, BOLUS);
        const int16_t a = prevY < y ? prevY : y, b = prevY < y ? y : prevY;
        p.g.drawFastVLine(x, a, b - a + 1, h >= 0 ? CARB_GAP : BOLUS_TEXT);
        prevY = y;
    }
    for (int16_t x = PLOT_LEFT; x <= PLOT_RIGHT; x += 6) p.g.drawFastHLine(x, zero, 3, GRAY);
    // Scale in the left margin: + up, - down, in g/h.
    char hi[8];
    snprintf(hi, sizeof hi, "+%d", (int)maxV);
    p.textRight(u8g2_font_helvR10_tf, PLOT_LEFT - 4, CHART_BOTTOM - CARB_AREA_H + 9, hi, CARBS, true);
    p.textRight(u8g2_font_helvR10_tf, PLOT_LEFT - 4, zero + 4, "0", GRAY, true);
    snprintf(hi, sizeof hi, "-%d", (int)maxV);
    p.textRight(u8g2_font_helvR10_tf, PLOT_LEFT - 4, CHART_BOTTOM - 1, hi, BOLUS_TEXT, true);
}

// The forecast BG at time `until`: the latest reading plus the pink bell minus the blue one, summed.
float forecastAt(const ScreenState& s, int64_t until) {
    const Reading& r = s.readings->latest();
    const float perGram = (float)s.isf / s.carbRatio;
    float bg = r.mgdl;
    for (int64_t t = r.epoch + 300; t <= until; t += 300) {  // the same steps and limits as drawPrediction
        bg += netRate(s, t - 150, 1.0f) * (5.0f / 60.0f) * perGram;
        if (bg < 39) bg = 39;
        if (bg > 401) bg = 401;
    }
    return bg;
}

// A dotted line, because the forecast is an estimate, not data: round dots every DOT_GAP pixels along the
// path. The spacing carries over from one segment to the next, so the dots stay even around bends.
constexpr float DOT_GAP = 5.0f;
float dotCarry = 0;  // distance walked since the last dot, across segments

void dottedSegment(Painter& p, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
    const float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f) return;
    for (float d = DOT_GAP - dotCarry; d <= len; d += DOT_GAP) {
        p.g.fillCircle((int16_t)lroundf(x0 + dx * d / len), (int16_t)lroundf(y0 + dy * d / len), 1, color);
        dotCarry = 0;
    }
    dotCarry = fmodf(dotCarry + len, DOT_GAP);
}

// Forecast: from the latest reading, step 5 minutes at a time and add what carbs raise and insulin lowers in
// that step: (carb g/h - insulin u/h x CR) x 5/60 x CF/CR. Insulin includes basal above or below the
// schedule, so a scheduled basal is taken to hold BG flat; past now it is scaled to the pill's IOB. No trend
// momentum. Drawn as hollow dots every
// 10 minutes in the future strip, with the end value, and the lowest point marked when it is below low.
void drawPrediction(Painter& p, const ScreenState& s) {
    if (!s.predictCurve || !live(s) || futureMin(s) <= 0 || s.isf <= 0 || s.carbRatio <= 0) return;
    if (s.readings == nullptr || s.readings->empty() || s.treatments == nullptr) return;
    if (ageMinutes(s) >= s.staleMinutes) return;  // never project from an old value
    if (pumpBehind(s)) return;                     // nor without the insulin the pump has given since
    const Reading& r = s.readings->latest();
    const float perGram = (float)s.isf / s.carbRatio;
    const int64_t end = s.now + (int64_t)futureMin(s) * 60;
    const float iobScale = 1.0f;  // the insulin drawn in blue, unscaled, so the curve matches the bells
    float bg = r.mgdl;
    int lowest = 999, endBg = r.mgdl;
    int64_t lowestT = 0;
    int16_t endX = 0, endY = 0;
    dotCarry = DOT_GAP;  // a dot right at the start
    for (int64_t t = r.epoch + 300; t <= end; t += 300) {
        const int64_t mid = t - 150;
        bg += netRate(s, mid, iobScale) * (5.0f / 60.0f) * perGram;
        if (bg < 39) bg = 39;
        if (bg > 401) bg = 401;
        if (t <= s.now) continue;
        const int v = (int)lroundf(bg);
        if (v >= 400 || v <= 40) {  // off the chart: end the line with a word, never run along the edge
            const int16_t x = timeX(s, t), y = chartY(v);
            const int16_t x0 = endX ? endX : timeX(s, s.now), y0 = endX ? endY : chartY(r.mgdl);
            dottedSegment(p, x0, y0, x, y, bgColor(v, s.limits));
            const bool high = v >= 400;
            const char* word = high ? "HIGH" : "LOW";
            const int16_t ww = p.textWidth(u8g2_font_helvB12_tf, word);
            int16_t lx = x + 4;
            if (lx + ww > PLOT_RIGHT) lx = x - 4 - ww;
            p.textRight(u8g2_font_helvB12_tf, lx + ww, high ? y + 16 : y - 6, word, bgColor(v, s.limits), true);
            return;
        }
        if (v < lowest) {
            lowest = v;
            lowestT = t;
        }
        endBg = v;
        const int16_t x = timeX(s, t), y = chartY(v);
        {  // a smooth line: BG plus the running sum of the pink bell minus the blue one
            const int16_t x0 = endX ? endX : timeX(s, s.now), y0 = endX ? endY : chartY(r.mgdl);
            dottedSegment(p, x0, y0, x, y, bgColor(v, s.limits));
        }
        endX = x;
        endY = y;
    }
    if (endX == 0) return;
    const bool lowMark = lowest < s.limits.low && lowestT > 0;
    const int16_t lowX = lowMark ? timeX(s, lowestT) : 0;
    // The end value, unless the low marker sits at the end and already says it.
    if (!lowMark || PLOT_RIGHT - lowX > 40) {
        char v[8];
        formatGlucose(endBg, s.units, v, sizeof v);
        const int16_t ly = endY < CHART_TOP + 22 ? endY + 20 : endY - 8;
        p.textRight(u8g2_font_helvB12_tf, PLOT_RIGHT, ly, v, bgColor(endBg, s.limits), true);
    }
    if (lowMark) {  // a triangle pointing at the lowest point, with its value, kept inside the chart
        const int16_t y = chartY(lowest);
        char lo[8];
        formatGlucose(lowest, s.units, lo, sizeof lo);
        const int16_t lw = p.textWidth(u8g2_font_helvB10_tf, lo);
        int16_t lx = lowX;
        if (lx + lw / 2 > PLOT_RIGHT) lx = PLOT_RIGHT - lw / 2;
        if (y + 30 <= CHART_BOTTOM) {
            p.g.fillTriangle(lowX - 5, y + 14, lowX + 5, y + 14, lowX, y + 6, BG_LOW);
            p.textCentered(u8g2_font_helvB10_tf, lx, y + 28, lo, BG_LOW, true);
        } else {
            p.g.fillTriangle(lowX - 5, y - 14, lowX + 5, y - 14, lowX, y - 6, BG_LOW);
            p.textCentered(u8g2_font_helvB10_tf, lx, y - 18, lo, BG_LOW, true);
        }
    }
}

// Delivered basal as a step line on its own scale (0 at the bottom of the chart).
void drawBasal(Painter& p, const ScreenState& s) {
    if (gBasals(s) == nullptr || gBasals(s)->empty()) return;
    const BasalBuffer& b = *gBasals(s);
    const int64_t start = graphStart(s);
    const int64_t end = graphEnd(s) < s.now ? graphEnd(s) : s.now;
    int maxCenti = 400;
    for (size_t i = 0; i < b.size(); i++) {
        if (b[i].epoch >= start - 3600 && b[i].centi * 5 / 4 > maxCenti) maxCenti = b[i].centi * 5 / 4;
    }
    auto y = [&](int centi) {
        return (int16_t)(CHART_BOTTOM - 1 - (int32_t)centi * (CHART_BOTTOM - CHART_TOP) / maxCenti);
    };
    if (s.schedCenti != nullptr) {  // scheduled basal, dashed (as in the Gluroo app)
        for (int16_t x = PLOT_LEFT; x < nowX(s); x += 8) {
            const int sc = scheduledCenti(s, xTime(s, x));
            if (sc > 0) p.g.drawFastHLine(x, y(sc), 4, BOLUS_TEXT);
        }
    }
    int16_t prevY = -1;
    for (size_t i = 0; i < b.size(); i++) {
        const int64_t from = b[i].epoch < start ? start : b[i].epoch;
        const int64_t next = i + 1 < b.size() ? b[i + 1].epoch : s.now;
        const int64_t stop = b[i].ends() && b[i].ends() < next ? b[i].ends() : next;
        // The record's own rate, then (when it ran out before the next record) the scheduled rate.
        for (int part = 0; part < 2; part++) {
            const int64_t f = part == 0 ? from : (stop > start ? stop : start);
            const int64_t to = part == 0 ? stop : next;
            if (part == 1 && (stop >= next || s.schedCenti == nullptr)) break;
            if (to <= start || f >= end || to <= f) continue;
            const int16_t x0 = timeX(s, f), x1 = timeX(s, to < end ? to : end);
            const int16_t yy = y(part == 0 ? b[i].centi : scheduledCenti(s, stop));
            if (prevY >= 0 && prevY != yy) {
                const int16_t top = prevY < yy ? prevY : yy, bot = prevY < yy ? yy : prevY;
                p.g.fillRect(x0 - 1, top - 1, 3, bot - top + 3, BASAL);
            }
            p.g.fillRect(x0, yy - 1, x1 - x0 + 1, 3, BASAL);
            prevY = yy;
        }
    }
}

// Labels on the graph never overlap: each one is checked against those already placed and moves up a
// row, or is left out when there is no room.
struct LabelPlacer {
    struct Box {
        int16_t x0, y0, x1, y1;
    };
    Box boxes[200];
    int n = 0;

    void reserve(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
        if (n < 200) boxes[n++] = {x0, y0, x1, y1};
    }
    bool free(int16_t x0, int16_t y0, int16_t x1, int16_t y1) const {
        for (int i = 0; i < n; i++) {
            if (x0 <= boxes[i].x1 && x1 >= boxes[i].x0 && y0 <= boxes[i].y1 && y1 >= boxes[i].y0) return false;
        }
        return true;
    }
    // Draws `text` centred on cx at `baseline`, or up to three rows higher; false when it fits nowhere.
    bool place(Painter& p, const uint8_t* font, int16_t cx, int16_t baseline, const char* text, uint16_t c) {
        p.u8.setFont(font);
        const int16_t w = p.u8.getUTF8Width(text), asc = p.u8.getFontAscent(), desc = p.u8.getFontDescent();
        int16_t x0 = cx - w / 2;
        if (x0 < PLOT_LEFT + LABEL_PAD) x0 = PLOT_LEFT + LABEL_PAD;
        if (x0 + w > PLOT_RIGHT - LABEL_PAD) x0 = PLOT_RIGHT - LABEL_PAD - w;
        // Each label sits in a black box LABEL_PAD larger than its text. Boxes may overlap each other's
        // margins, but a new box must not cover the text of a label already drawn.
        for (int row = 0; row < 4; row++) {
            const int16_t b = baseline - row * (asc - desc + LABEL_PAD + 1);
            const int16_t bx0 = x0 - LABEL_PAD, by0 = b - asc - LABEL_PAD, bx1 = x0 + w + LABEL_PAD, by1 = b - desc + LABEL_PAD;
            if (by0 < CHART_TOP + 1) return false;
            if (free(bx0, by0, bx1, by1)) {
                p.text(font, x0, b, text, c, true);
                reserve(x0, b - asc, x0 + w, b - desc);
                return true;
            }
        }
        return false;
    }
};

// Boluses as bars rising from the bottom with their units; carbs as a pink dot with "30g" above.
void drawTreatments(Painter& p, const ScreenState& s) {
    if (gTreatments(s) == nullptr) return;
    const TreatmentBuffer& tb = *gTreatments(s);
    const uint8_t* font = u8g2_font_helvB12_tf;
    static LabelPlacer labels;  // 1.6 KB: kept off the stack
    labels.n = 0;
    // The carb scale on the left is text too.
    labels.reserve(0, CHART_BOTTOM - CARB_AREA_H - 8, PLOT_LEFT, CHART_BOTTOM);

    // Bars and dots first, so labels are drawn over them; newest first, so the latest labels win.
    static int16_t tops[MAX_TREATMENTS];
    for (size_t i = 0; i < tb.size(); i++) {
        const Treatment& t = tb[i];
        tops[i] = -1;
        if (!inWindow(s, t.epoch) || t.epoch > s.now) continue;
        const int16_t x = timeX(s, t.epoch);
        int16_t top = CHART_BOTTOM;
        if (t.insulinCenti) {
            int16_t h = 8 + t.insulinCenti * 8 / 100;
            if (h > 44) h = 44;
            p.g.fillRect(x - 3, CHART_BOTTOM - h, 6, h, t.automatic ? BASAL : BOLUS);
            labels.reserve(x - 3, CHART_BOTTOM - h, x + 3, CHART_BOTTOM);
            top = CHART_BOTTOM - h;
        }
        if (t.carbs && !t.insulinCenti) {  // a separate bolus within 5 minutes: sit above its bar
            for (size_t j = 0; j < tb.size(); j++) {
                const Treatment& o = tb[j];
                if (o.insulinCenti && o.epoch > t.epoch - 300 && o.epoch < t.epoch + 300) {
                    int16_t h = 8 + o.insulinCenti * 8 / 100;
                    if (h > 44) h = 44;
                    if (CHART_BOTTOM - h < top) top = CHART_BOTTOM - h;
                }
            }
        }
        if (t.carbs) {
            const int16_t cy = top - (top < CHART_BOTTOM ? 24 : 7);
            p.g.fillCircle(x, cy, 4, CARBS);
            labels.reserve(x - 4, cy - 4, x + 4, cy + 4);
            top = cy - 4;
        }
        tops[i] = top;
    }
    for (size_t k = tb.size(); k-- > 0;) {
        const Treatment& t = tb[k];
        if (tops[k] < 0) continue;
        const int16_t x = timeX(s, t.epoch);
        const int16_t barTop = t.insulinCenti ? CHART_BOTTOM - (int16_t)(8 + (t.insulinCenti * 8 / 100 > 36 ? 36 : t.insulinCenti * 8 / 100)) : CHART_BOTTOM;
        if (t.insulinCenti) {
            char u[8];
            formatUnits(t.insulinCenti, u, sizeof u, false);
            labels.place(p, font, x, barTop - 4, u, BOLUS_TEXT);
        }
        if (t.carbs) {
            char g[8];
            snprintf(g, sizeof g, "%ug", (unsigned)t.carbs);
            labels.place(p, font, x, tops[k] - 3, g, CARBS);
        }
    }
}

void drawReadings(Painter& p, const ScreenState& s) {
    const ReadingBuffer& rb = gReadings(s);
    const int16_t r = 2;  // the same on 6, 12 and 24 h: packed closer, they run together into a bold line
    for (size_t i = 0; i < rb.size(); i++) {
        if (!inWindow(s, rb[i].epoch) || rb[i].epoch > s.now) continue;
        const bool current = live(s) && i + 1 == rb.size() && ageMinutes(s) < s.staleMinutes;
        p.g.fillCircle(timeX(s, rb[i].epoch), chartY(rb[i].mgdl), current ? 4 : r, bgColor(rb[i].mgdl, s.limits));
    }
}

// "Mon 9:36p - 3:36a", or with both days when the window crosses midnight: "Mon 9:36p - Tue 3:36a".
void formatWindow(const ScreenState& s, char* out, size_t len) {
    static const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    auto day = [&](int64_t utc) {
        const int64_t local = utc + s.utcOffset;
        const int64_t d = (local >= 0 ? local : local - 86399) / 86400;
        return (int)(((d + 4) % 7 + 7) % 7);  // 1 Jan 1970 was a Thursday
    };
    char a[10], b[10];
    formatShortTime(s, graphStart(s), a, sizeof a);
    formatShortTime(s, graphEnd(s), b, sizeof b);
    const int d0 = day(graphStart(s)), d1 = day(graphEnd(s));
    if (d0 == d1) {
        snprintf(out, len, "%s %s - %s", days[d0], a, b);
    } else {
        snprintf(out, len, "%s %s - %s %s", days[d0], a, days[d1], b);
    }
}

// Looking back: which stretch this is, and whether its data is still on the way.
void drawHistoryBanner(Painter& p, const ScreenState& s) {
    char range[40];
    formatWindow(s, range, sizeof range);
    const uint8_t* f = u8g2_font_helvB12_tf;
    const int16_t w = p.textWidth(f, range) + 20, cx = (PLOT_LEFT + PLOT_RIGHT) / 2;
    p.g.fillRoundRect(cx - w / 2, CHART_TOP + 3, w, 20, 6, DIM);
    p.textCentered(f, cx, CHART_TOP + 18, range, WHITE);
    const int16_t cy = (CHART_TOP + CHART_BOTTOM) / 2;
    if (s.history == HistoryState::Loading) {
        p.textCentered(u8g2_font_helvB18_tf, cx, cy, "Loading...", GRAY);
    } else if (s.history == HistoryState::Failed) {
        p.textCentered(u8g2_font_helvB18_tf, cx, cy, "Could not load this time", BG_HIGH);
        p.textCentered(u8g2_font_helvR12_tf, cx, cy + 22, "tap the graph or swipe to try again", GRAY);
    }
}

void drawValueAndGraph(Painter& p, const ScreenState& s) {
    const bool stale = ageMinutes(s) >= s.staleMinutes;
    drawHeader(p, s, stale);
    drawAxes(p, s);
    hits.graph = {0, (int16_t)(CHART_TOP - 4), (int16_t)(W - 1), (int16_t)(H - 1)};
    {  // the window length, bottom left under the carb scale
        char win[8];
        snprintf(win, sizeof win, "%dh", (int)(s.windowSeconds / 3600));
        p.text(u8g2_font_helvB12_tf, 2, H - 6, win, live(s) ? GRAY : WHITE);
    }
    if (!live(s)) {  // looking back: a button bottom right to return to now
        const int16_t x0 = W - NOW_BUTTON_W - 1, y0 = H - NOW_BUTTON_H - 1;
        p.g.fillRoundRect(x0, y0, NOW_BUTTON_W, NOW_BUTTON_H, 6, BG_IN_RANGE);
        p.textCentered(u8g2_font_helvB12_tf, x0 + NOW_BUTTON_W / 2, y0 + 16, "NOW", BLACK);
        hits.now = {(int16_t)(x0 - 20), (int16_t)(y0 - 14), (int16_t)(W - 1), (int16_t)(H - 1)};  // a generous target
    }
    if (!s.clockValid || (!live(s) && s.history != HistoryState::Ready)) {
        if (s.clockValid) drawHistoryBanner(p, s);
        drawInfoBox(p, s);
        return;
    }
    if (stale && live(s)) {
        // No readings since the last real one: hatch that stretch gray so it never reads as data.
        const int64_t last = s.readings->latest().epoch;  // may be before the window: hatch all of it
        const int16_t x0 = last < graphStart(s) ? PLOT_LEFT : timeX(s, last) + 6;
        for (int16_t y = CHART_TOP; y < CHART_BOTTOM; y++) {
            for (int16_t x = x0 < PLOT_LEFT ? PLOT_LEFT : x0; x < nowX(s); x++) {
                if ((x + y) % 9 == 0) p.g.drawPixel(x, y, DIM);
            }
        }
    }
    computeBells(s);
    if (s.netBell) {
        drawNetBell(p, s);
    } else {
        drawCarbsOnBoard(p, s);
        drawInsulinCurve(p, s);
    }
    if (futureMin(s) > 0) {  // "now" divider before the projected part
        for (int16_t y = CHART_TOP; y < CHART_BOTTOM; y += 4) p.g.drawFastVLine(nowX(s), y, 2, GRAY);
    }
    drawBasal(p, s);
    drawReadings(p, s);
    drawPrediction(p, s);
    drawTreatments(p, s);
    if (!live(s)) drawHistoryBanner(p, s);
    drawInfoBox(p, s);
}

void drawLargeValue(Painter& p, const ScreenState& s) {
    const int minutes = ageMinutes(s);
    const bool stale = minutes >= s.staleMinutes;
    char clock[12], age[16], delta[10];
    formatClock(s, clock, sizeof clock);
    p.textCentered(u8g2_font_helvB24_tf, W / 2, 36, clock, GRAY);

    const Reading& r = s.readings->latest();
    char value[8];
    formatGlucose(r.mgdl, s.units, value, sizeof value);
    const bool word = r.mgdl <= 39 || r.mgdl >= 401;
    const uint8_t* font = word ? u8g2_font_logisoso58_tr : u8g2_font_logisoso92_tn;
    const bool hidden = minutes >= s.hideMinutes;
    if (hidden) {
        snprintf(value, sizeof value, "---");
        font = u8g2_font_logisoso58_tr;
    }
    const uint16_t color = stale ? GRAY : bgColor(r.mgdl, s.limits);
    const int16_t valueW = p.scaledWidth(font, value, 2);
    const bool hasDelta = !stale && formatDelta(*s.readings, s.units, delta, sizeof delta);
    const float len = doubled(r.trend) ? 60 : 80;
    const int16_t aw = stale || isnan(trendAngle(r.trend)) ? 0 : arrowsWidth(r.trend, len);
    const int16_t sideW = aw > 0 ? aw + 28 : 0;
    const int16_t x = (W - valueW - sideW) / 2;
    const int16_t baseline = word || hidden ? 210 : 248;
    p.textScaled(font, x, baseline, value, color, 2);
    if (stale && !hidden) {
        p.u8.setFont(font);
        const int16_t mid = baseline - p.u8.getFontAscent();
        p.g.fillRect(x - 6, mid - 6, valueW + 12, 12, BG_HIGH);
    }
    if (aw > 0) {
        const int16_t ax = x + valueW + 28 + aw / 2;
        trendArrows(p, ax, 128, len, r.trend, color);
        if (hasDelta) p.textCentered(u8g2_font_helvB24_tf, ax, 214, delta, WHITE);
    }

    if (minutes < 0) {
        snprintf(age, sizeof age, " ");
    } else if (minutes < 60) {
        snprintf(age, sizeof age, "%d min ago", minutes);
    } else {
        snprintf(age, sizeof age, "%d h ago", minutes / 60);
    }
    if (stale) {
        char gap[16], banner[32];
        formatGap(minutes, gap, sizeof gap);
        snprintf(banner, sizeof banner, "NO NEW BG  %s", gap);
        p.textCentered(u8g2_font_helvB24_tf, W / 2, 308, banner, BG_HIGH);
    } else if (s.clockValid && (s.treatments != nullptr || s.haveOnBoard)) {
        char v[10], line[40];
        formatUnits(iobNow(s), v, sizeof v, true);
        const int ac = activeCarbs(s);
        if (ac >= 0) {
            snprintf(line, sizeof line, "IOB %s   COB %dg", v, ac);
        } else {
            snprintf(line, sizeof line, "IOB %s", v);
        }
        p.text(u8g2_font_helvB18_tf, 16, 306, line, s.onBoardStale ? GRAY : BOLUS_TEXT);
        p.textRight(u8g2_font_helvR18_tf, W - 16, 306, age, minutes >= s.warnMinutes ? BG_HIGH : GRAY);
    } else {
        p.textCentered(u8g2_font_helvR18_tf, W / 2, 306, age, stale ? BG_HIGH : GRAY);
    }
}

void drawMessage(Painter& p, const ScreenState& s, uint16_t titleColor) {
    char clock[12];
    formatClock(s, clock, sizeof clock);
    if (s.clockValid) p.textCentered(u8g2_font_helvB18_tf, W / 2, 36, clock, GRAY);
    const uint8_t* titleFont = p.textWidth(u8g2_font_helvB24_tf, s.title) <= W - 16 ? u8g2_font_helvB24_tf
                                                                                     : u8g2_font_helvB18_tf;
    p.textCentered(titleFont, W / 2, 112, s.title, titleColor);
    p.textCentered(u8g2_font_helvR18_tf, W / 2, 172, s.line1, WHITE);
    p.textCentered(u8g2_font_helvR18_tf, W / 2, 208, s.line2, WHITE);
    p.textCentered(u8g2_font_helvB18_tf, W / 2, 256, s.line3, NOTICE);
}

}  // namespace

const HitAreas& lastHitAreas() { return hits; }

namespace {
// What the badge shows, worked out once for drawing and for badgeKey().
struct Badge {
    bool show = false, stale = false, hidden = false, warn = false;
    int mgdl = 0, minutes = 0;
    Trend trend = Trend::None;
    uint16_t color = GRAY;
};

Badge badgeFor(const ScreenState& s) {
    Badge b;
    if (s.readings == nullptr || s.readings->empty() || !s.clockValid) return b;
    const Reading& r = s.readings->latest();
    b.show = true;
    b.mgdl = r.mgdl;
    b.trend = r.trend;
    b.minutes = ageMinutes(s);
    b.stale = b.minutes >= s.staleMinutes;
    b.hidden = b.minutes >= s.hideMinutes;
    b.warn = b.minutes >= s.warnMinutes;
    b.color = b.stale ? GRAY : bgColor(r.mgdl, s.limits);
    return b;
}
}  // namespace

void drawBgBadge(GFXcanvas16& gfx, U8G2_FOR_ADAFRUIT_GFX& u8, const ScreenState& s, int16_t x, int16_t y, int16_t w) {
    const Badge b = badgeFor(s);
    if (!b.show) return;
    u8.begin(gfx);
    u8.setFontMode(1);
    u8.setFontDirection(0);
    Painter p{gfx, u8};
    char value[8];
    formatGlucose(b.mgdl, s.units, value, sizeof value);
    const bool word = b.mgdl <= 39 || b.mgdl >= 401;
    const uint8_t* font = word || b.hidden ? u8g2_font_helvB24_tf : u8g2_font_logisoso38_tn;
    if (b.hidden) snprintf(value, sizeof value, "---");
    // Value and arrow centred in the box; the arrow only while the value is current.
    const bool arrow = !b.stale && !isnan(trendAngle(b.trend));
    const float len = doubled(b.trend) ? 16 : 22;
    const int16_t aw = arrow ? arrowsWidth(b.trend, len) + 6 : 0;
    const int16_t vw = p.textWidth(font, value);
    const int16_t left = x + (w - vw - aw) / 2;
    const int16_t base = y + 46;
    p.text(font, left, base, value, b.color);
    if (b.stale && !b.hidden) gfx.fillRect(left - 3, base - 22, vw + 6, 4, BG_HIGH);
    if (arrow) trendArrows(p, left + vw + 6 + aw / 2 - 3, base - 19, len, b.trend, b.color);
    // Age, or "NO NEW BG" once stale.
    char line[20];
    if (b.stale) snprintf(line, sizeof line, "NO NEW BG");
    else if (b.minutes < 60) snprintf(line, sizeof line, "%d min", b.minutes);
    else snprintf(line, sizeof line, "%d h", b.minutes / 60);
    p.textCentered(u8g2_font_helvB12_tf, x + w / 2, y + 72, line, b.stale || b.warn ? BG_HIGH : GRAY);
    if (b.stale) {
        char gap[16];
        formatGap(b.minutes, gap, sizeof gap);
        p.textCentered(u8g2_font_helvR12_tf, x + w / 2, y + 90, gap, BG_HIGH);
    }
}

uint32_t badgeKey(const ScreenState& s) {
    const Badge b = badgeFor(s);
    if (!b.show) return 0;
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix(b.mgdl);
    mix((uint32_t)b.trend);
    mix(b.minutes);
    mix(b.stale | (b.hidden << 1) | (b.warn << 2));
    mix(b.color);
    mix((uint32_t)s.units);
    return h | 1;
}

void renderScreen(GFXcanvas16& gfx, U8G2_FOR_ADAFRUIT_GFX& u8, const ScreenState& s) {
    hits = HitAreas();
    gfx.fillScreen(BLACK);
    u8.begin(gfx);
    u8.setFontMode(1);
    u8.setFontDirection(0);
    Painter p{gfx, u8};

    switch (s.mode) {
        case ScreenMode::Setup:
            drawMessage(p, s, BG_IN_RANGE);
            break;
        case ScreenMode::Connecting:
        case ScreenMode::Waiting:
            drawMessage(p, s, WHITE);
            break;
        case ScreenMode::Error:
            drawMessage(p, s, BG_HIGH);
            break;
        case ScreenMode::Glucose:
            if (s.readings == nullptr || s.readings->empty()) {
                drawMessage(p, s, WHITE);
            } else if (s.view == View::LargeValue) {
                drawLargeValue(p, s);
            } else {
                drawValueAndGraph(p, s);
            }
            break;
    }
    (void)DIM;
}
