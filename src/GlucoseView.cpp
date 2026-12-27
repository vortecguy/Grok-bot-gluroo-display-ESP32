#include "GlucoseView.h"

#include <esp_heap_caps.h>
#include <time.h>

#include <new>

#include "Config.h"

namespace gview {
namespace {

constexpr uint32_t DOUBLE_TAP_MS = 400;
constexpr uint32_t INFO_MS = 60 * 1000UL;
constexpr int64_t MAX_LOOKBACK_SECONDS = 30 * 86400LL;  // how far back swiping goes

ScreenState screen;
String title, line1, line2, line3, infoLine1, infoLine2;
bool dirty = true;
int lastMinute = -1;
uint32_t lastKey = 0;

// Looking back: the graph ends at histEnd (0 = live).
int64_t histEnd = 0;
glucose::History* hist = nullptr;  // the last window the feed fetched (PSRAM)
uint32_t histSeen = 0;
bool histRequested = false;
uint32_t lastTouchMs = 0;
uint32_t infoUntilMs = 0;  // the settings address shows under the clock until then
uint32_t clockTapMs = 0;   // a first tap on the clock, waiting to see if a second one follows

int64_t utcNow() { return (int64_t)time(nullptr); }
bool clockSet() { return utcNow() > 1700000000; }
int64_t windowSeconds() { return (int64_t)config.graphHours * 3600; }

HistoryState historyState() {
    if (histEnd == 0) return HistoryState::Ready;
    if (hist && hist->end == histEnd && hist->window == windowSeconds()) return hist->ok ? HistoryState::Ready
                                                                                         : HistoryState::Failed;
    return HistoryState::Loading;
}

void lookAt(int64_t end) {
    histEnd = end;
    histRequested = false;
    if (end == 0) glucose::requestHistory(0, 0);
    dirty = true;
}

void setMessage(ScreenMode mode, const String& t, const String& a, const String& b, const String& c) {
    if (screen.mode != mode || title != t || line1 != a || line2 != b || line3 != c) dirty = true;
    screen.mode = mode;
    title = t;
    line1 = a;
    line2 = b;
    line3 = c;
}

// A cheap fingerprint of what the data shows, so a redraw happens only when it changes.
uint32_t dataKey(const glucose::Data& d) {
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix(d.readings.size());
    if (!d.readings.empty()) {
        mix((uint32_t)d.readings.latest().epoch);
        mix(d.readings.latest().mgdl);
    }
    mix(d.treatments.size());
    if (!d.treatments.empty()) mix((uint32_t)d.treatments[d.treatments.size() - 1].epoch);
    mix(d.basals.size());
    if (!d.basals.empty()) mix((uint32_t)d.basals.latest().epoch);
    mix(d.onBoardIob);
    mix(d.onBoardCob);
    mix(d.haveResult | (d.haveTreatments << 1) | (d.tokenRejected << 2) | ((uint32_t)d.result << 3));
    return h;
}

}  // namespace

void begin() {
    if (void* m = heap_caps_malloc(sizeof(glucose::History), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))
        hist = new (m) glucose::History();
}

void update(const glucose::Data& d, const uint16_t* schedSlots, Mic mic, const String& infoUrl, const String& infoHost) {
    const bool clockOk = clockSet();
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    if (lt.tm_min != lastMinute) {
        lastMinute = lt.tm_min;
        dirty = true;
    }
    const uint32_t key = dataKey(d);
    if (key != lastKey) {
        lastKey = key;
        dirty = true;
    }
    if (hist && glucose::takeHistory(*hist, histSeen)) dirty = true;

    screen.clockValid = clockOk;
    screen.now = utcNow();
    screen.hour = lt.tm_hour;
    screen.minute = lt.tm_min;
    screen.use24h = config.use24h;
    screen.limits = config.limits;
    screen.units = config.units;
    screen.readings = &d.readings;
    screen.treatments = config.treatmentsOn() && d.haveTreatments ? &d.treatments : nullptr;
    screen.basals = config.treatmentsOn() && d.haveTreatments ? &d.basals : nullptr;
    screen.iobMinutes = config.iobMinutes;
    screen.carbMinutes = config.carbMinutes;
    screen.carbPeakMin = config.carbPeakMin;
    screen.insulinDiaMin = config.insulinDiaMin;
    screen.insulinPeakMin = config.insulinPeakMin;
    screen.schedCenti = schedSlots;
    screen.insulinCurve = true;
    screen.futureMinutes = config.futureStripOn() ? 120 : 0;
    screen.predictCurve = config.forecastOn();
    screen.isf = config.isf;
    screen.carbRatio = config.carbRatio;
    screen.haveOnBoard = config.treatmentsOn() && d.onBoardIob != gluroo::NO_VALUE;
    screen.iobCenti = d.onBoardIob;
    screen.onBoardStale = screen.haveOnBoard && millis() - d.onBoardMs > 10 * 60 * 1000UL;
    screen.staleMinutes = config.staleMinutes;
    screen.cobGrams = d.onBoardCob == gluroo::NO_VALUE ? -1 : d.onBoardCob;
    {
        // UTC offset from the local and UTC breakdowns of the same moment (newlib has no tm_gmtoff).
        time_t t0 = (time_t)screen.now;
        struct tm g;
        gmtime_r(&t0, &g);
        int32_t off = (lt.tm_hour - g.tm_hour) * 3600 + (lt.tm_min - g.tm_min) * 60;
        if (off > 14 * 3600) off -= 86400;  // local and UTC fall on different days
        if (off < -12 * 3600) off += 86400;
        screen.utcOffset = off;
    }
    const View view = config.view == 1 ? View::LargeValue : View::ValueAndGraph;
    if (view != screen.view) dirty = true;
    screen.view = view;
    screen.windowSeconds = windowSeconds();

    // Looking back: ask the feed for the window once "Loading..." is on screen; back to now when left alone.
    if (histEnd != 0 && millis() - lastTouchMs > config.historyIdleSec * 1000UL) lookAt(0);
    const HistoryState hs = historyState();
    if (hs == HistoryState::Loading && !histRequested) {
        glucose::requestHistory(histEnd, windowSeconds());
        histRequested = true;
    }
    if (hs != screen.history) dirty = true;
    screen.viewEnd = histEnd;
    screen.history = hs;
    const bool histReady = histEnd != 0 && hs == HistoryState::Ready;
    screen.graphReadings = histReady ? &hist->readings : nullptr;
    screen.graphTreatments = histReady ? &hist->treatments : nullptr;
    screen.graphBasals = histReady ? &hist->basals : nullptr;

    if (infoUntilMs && (int32_t)(millis() - infoUntilMs) >= 0) {
        infoUntilMs = 0;
        dirty = true;
    }
    if (infoUntilMs && infoUrl.length()) {
        infoLine1 = infoUrl;
        infoLine2 = infoHost;
        screen.infoLine1 = infoLine1.c_str();
        screen.infoLine2 = infoLine2.c_str();
    } else {
        screen.infoLine1 = screen.infoLine2 = nullptr;
    }
    if (config.showCarbs != screen.showCarbs || config.showInsulin != screen.showInsulin) dirty = true;
    screen.showCarbs = config.showCarbs;
    screen.showInsulin = config.showInsulin;
    const bool problem = d.haveResult && d.result != gluroo::Result::Ok;
    if (problem != screen.fetchProblem) dirty = true;
    screen.fetchProblem = problem;
    if (mic != screen.mic) dirty = true;
    screen.mic = mic;

    if (d.tokenRejected) {
        if (d.source == GlucoseSource::Dexcom)
            setMessage(ScreenMode::Error, "Dexcom refused the login", "Check the Dexcom username and password,",
                       "then enter them at " + infoUrl, "");
        else
            setMessage(ScreenMode::Error, "Gluroo rejected the token", "Check the token in Gluroo's Global Connect,",
                       "then enter it at " + infoUrl, "");
    } else if (!clockOk) {
        setMessage(ScreenMode::Waiting, "Setting the clock", "", "", "");
    } else if (d.readings.empty()) {
        setMessage(d.haveResult && d.result != gluroo::Result::Ok ? ScreenMode::Error : ScreenMode::Waiting,
                   d.haveResult ? glucose::describe(d) : String("Loading ") + config.sourceName() + " data",
                   d.haveResult && d.result != gluroo::Result::Ok ? "Retrying every minute" : "", "", "");
    } else {
        if (screen.mode != ScreenMode::Glucose) dirty = true;
        screen.mode = ScreenMode::Glucose;
    }
    screen.title = title.c_str();
    screen.line1 = line1.c_str();
    screen.line2 = line2.c_str();
    screen.line3 = line3.c_str();
}

bool needsDraw() { return dirty; }
void invalidate() { dirty = true; }

void draw(GFXcanvas16& g, U8G2_FOR_ADAFRUIT_GFX& u8) {
    renderScreen(g, u8, screen);
    dirty = false;
}

Action tap(int16_t x, int16_t y) {
    lastTouchMs = millis();
    Serial.printf("[touch] glucose tap at %d,%d\n", x, y);
    if (screen.mode != ScreenMode::Glucose) {
        return screen.mic != Mic::Off ? Action::AskGrok : Action::None;  // a message screen: a tap asks Grok
    }
    if (config.view == 1) {  // large number: any tap brings the graph back
        config.view = 0;
        config.save();
        dirty = true;
        return Action::None;
    }
    const HitAreas& h = lastHitAreas();
    if (h.mic.contains(x, y)) return Action::AskGrok;
    if (histEnd != 0 && h.now.contains(x, y)) {
        lookAt(0);
        return Action::None;
    }
    if (h.clock.contains(x, y)) {  // one tap speaks; a double tap shows the settings address for a minute
        if (clockTapMs != 0 && millis() - clockTapMs < DOUBLE_TAP_MS) {
            clockTapMs = 0;
            infoUntilMs = infoUntilMs ? 0 : millis() + INFO_MS;
            dirty = true;
        } else {
            clockTapMs = millis();
        }
        return Action::None;
    }
    if (h.carbs.contains(x, y)) {
        config.showCarbs = !config.showCarbs;
    } else if (h.insulin.contains(x, y)) {
        config.showInsulin = !config.showInsulin;
    } else if (h.value.contains(x, y)) {
        config.view = 1;
    } else if (h.graph.contains(x, y)) {
        if (historyState() == HistoryState::Failed) {
            histRequested = false;  // try that window again
            glucose::requestHistory(histEnd, windowSeconds());
            histRequested = true;
            if (hist) hist->end = 0;  // shows "Loading..." until the new answer
        } else {
            config.graphHours = config.graphHours == 6 ? 12 : (config.graphHours == 12 ? 24 : 6);
            glucose::setWindowHours(config.graphHours);
            histRequested = false;
        }
    } else {
        return Action::None;
    }
    config.save();
    dirty = true;
    return Action::None;
}

// Right: the window before this one; left: the next one, up to now.
void swipe(bool right, int16_t y) {
    lastTouchMs = millis();
    Serial.printf("[touch] glucose swipe %s at y %d\n", right ? "right" : "left", y);
    if (screen.mode != ScreenMode::Glucose || config.view == 1 || !clockSet()) return;
    if (y < lastHitAreas().graph.y0) return;  // only on the graph
    const int64_t now = utcNow(), window = windowSeconds();
    if (right) {
        int64_t end = (histEnd ? histEnd : now) - window;
        if (end < now - MAX_LOOKBACK_SECONDS) end += window;
        lookAt(end);
    } else if (histEnd != 0) {
        const int64_t end = histEnd + window;
        lookAt(end >= now - 60 ? 0 : end);
    }
}

Action poll() {
    if (clockTapMs != 0 && millis() - clockTapMs >= DOUBLE_TAP_MS) {
        clockTapMs = 0;
        return Action::SpeakBg;
    }
    return Action::None;
}

const ScreenState& state() { return screen; }
bool showingGlucose() { return screen.mode == ScreenMode::Glucose; }

}  // namespace gview
