// Renders screens with the firmware's own drawing code into PPM images: make -C test/host preview
// Made-up readings only.
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

#include <cmath>
#include <cstdio>

#include "Render.h"

static const int64_t NOW = 1795430000;

static void render(const char* name, const ScreenState& s) {
    GFXcanvas16 c(480, 320);
    U8G2_FOR_ADAFRUIT_GFX u8;
    renderScreen(c, u8, s);
    char path[128];
    snprintf(path, sizeof path, "build/glucose/%s.ppm", name);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6\n480 320\n255\n");
    for (int i = 0; i < 480 * 320; i++) {
        const uint16_t px = c.getBuffer()[i];
        const uint8_t rgb[3] = {(uint8_t)(((px >> 11) & 0x1F) * 255 / 31), (uint8_t)(((px >> 5) & 0x3F) * 255 / 63),
                                (uint8_t)((px & 0x1F) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("wrote %s\n", path);
}

static ReadingBuffer series(double (*f)(double), Trend trend, int ageMin = 2) {
    ReadingBuffer rb;
    for (int i = 72; i >= 0; i--) {
        const double t = i / 72.0;
        rb.add({NOW - ageMin * 60 - i * 300, (int16_t)lround(f(t)), i == 0 ? trend : Trend::Flat});
    }
    return rb;
}

static ScreenState base(const ReadingBuffer* rb) {
    ScreenState s;
    s.mode = ScreenMode::Glucose;
    s.readings = rb;
    s.now = NOW;
    s.clockValid = true;
    s.hour = 14;
    s.minute = 35;
    return s;
}

// ---- Screens for the documentation (docs/screens): one made-up day, nobody's real data. ----
// Local time at NOW is 1:05 PM. Breakfast at 7:30 (30 g, 3 u), lunch at 12:20 (45 g, pre-bolused 4.5 u at
// 12:05), a small correction at 10:10, an evening meal and overnight the day before.
static const int DOC_LOCAL_MIN = 13 * 60 + 5;
static double docBg(double minutesAgo) {
    // Keypoints: minutes before now -> mg/dL, joined with a smooth (cosine) blend.
    static const double k[][2] = {{0, 158},    {12, 150},   {25, 138},   {40, 120},   {60, 110},  {90, 112},
                                  {130, 118},  {175, 125},  {200, 140},  {225, 128},  {260, 120}, {300, 146},
                                  {335, 172},  {365, 150},  {400, 126},  {440, 118},  {520, 112}, {600, 104},
                                  {700, 98},   {780, 95},   {860, 102},  {930, 120},  {990, 168}, {1050, 196},
                                  {1110, 182}, {1170, 150}, {1250, 132}, {1400, 126}, {1600, 118}, {1900, 120}};
    const int n = sizeof k / sizeof k[0];
    if (minutesAgo <= k[0][0]) return k[0][1];
    for (int i = 1; i < n; i++) {
        if (minutesAgo <= k[i][0]) {
            const double f = (minutesAgo - k[i - 1][0]) / (k[i][0] - k[i - 1][0]);
            const double w = (1 - cos(f * M_PI)) / 2;
            return k[i - 1][1] + (k[i][1] - k[i - 1][1]) * w + 2.5 * sin(minutesAgo * 0.7);
        }
    }
    return k[n - 1][1];
}

static void writeHits(FILE* f, const char* name, const HitBox& b) {
    fprintf(f, "  \"%s\": [%d, %d, %d, %d],\n", name, b.x0, b.y0, b.x1, b.y1);
}

static void renderDocs() {
    static ReadingBuffer rb;
    for (int m = 1800; m >= 2; m -= 5) rb.add({NOW - m * 60, (int16_t)lround(docBg(m)), Trend::Flat});
    // The latest reading: 158, rising.
    rb.add({NOW - 120, 158, Trend::FortyFiveUp});
    static TreatmentBuffer tb;
    const int ev[][3] = {{60, 450, 0},    // 12:05 lunch pre-bolus 4.5 u
                         {45, 0, 45},     // 12:20 lunch 45 g
                         {175, 120, 0},   // 10:10 correction 1.2 u
                         {335, 300, 30},  // 7:30 breakfast 30 g + 3 u
                         {1080, 600, 60}, // 7:05 PM yesterday, dinner
                         {1180, 150, 0}};
    for (auto& e : ev) {
        Treatment t;
        t.epoch = NOW - e[0] * 60;
        t.insulinCenti = e[1];
        t.carbs = e[2];
        tb.add(t);
    }
    static BasalBuffer bb;
    const int br[][2] = {{1900, 90},  {1700, 110}, {1500, 90},  {1350, 70},  {1200, 120}, {1050, 150}, {960, 110},
                         {840, 90},   {720, 80},   {600, 100},  {470, 110},  {400, 140},  {330, 160},  {280, 110},
                         {220, 100},  {170, 80},   {120, 100},  {80, 110},   {40, 130},   {14, 120}};
    for (auto& r : br) bb.add({NOW - r[0] * 60, (uint16_t)r[1]});
    // A neutral example schedule: 0.9 u/hr overnight, 1.1 from 6:00, 1.0 from 12:00.
    static uint16_t sched[48];
    for (int i = 0; i < 48; i++) sched[i] = i < 12 ? 90 : (i < 24 ? 110 : 100);

    ScreenState d;
    d.mode = ScreenMode::Glucose;
    d.view = View::ValueAndGraph;
    d.readings = &rb;
    d.treatments = &tb;
    d.basals = &bb;
    d.schedCenti = sched;
    d.now = NOW;
    d.clockValid = true;
    d.hour = DOC_LOCAL_MIN / 60;
    d.minute = DOC_LOCAL_MIN % 60;
    d.utcOffset = (int32_t)(DOC_LOCAL_MIN * 60 - NOW % 86400);
    d.haveOnBoard = true;
    d.iobCenti = 410;
    d.isf = 50;
    d.carbRatio = 10;
    d.limits.high = 180;
    d.limits.low = 70;
    d.predictCurve = true;  // as on the device: the forecast setting is on by default
    render("doc_main", d);
    // The annotated tour and touch diagrams show the microphone icon (the setting is off by default, so the plain
    // screenshots don't). Its file name has no doc_ prefix, so it is not copied to docs/screens. Hits come from it.
    ScreenState tour = d;
    tour.mic = Mic::Listening;
    render("tour_main", tour);
    FILE* f = fopen("build/glucose/doc_hits.json", "w");
    fprintf(f, "{\n");
    const HitAreas h = lastHitAreas();
    writeHits(f, "value", h.value);
    writeHits(f, "carbs", h.carbs);
    writeHits(f, "insulin", h.insulin);
    writeHits(f, "clock", h.clock);
    writeHits(f, "graph", h.graph);

    ScreenState x = d;
    x.view = View::LargeValue;
    render("doc_large", x);
    x = d;
    x.windowSeconds = 12 * 3600;
    render("doc_12h", x);
    x.windowSeconds = 24 * 3600;
    render("doc_24h", x);
    x = d;
    x.showCarbs = false;
    render("doc_ac_hidden", x);
    x = d;
    x.showInsulin = false;
    render("doc_iob_hidden", x);
    x = d;
    x.viewEnd = NOW - 6 * 3600;
    x.graphReadings = &rb;
    x.graphTreatments = &tb;
    x.graphBasals = &bb;
    render("doc_history", x);
    writeHits(f, "now", lastHitAreas().now);
    fprintf(f, "  \"size\": [480, 320]\n}\n");
    fclose(f);
    x.history = HistoryState::Loading;
    render("doc_history_loading", x);
    x = d;
    x.infoLine1 = "http://192.168.1.50";
    x.infoLine2 = "grokbot-kitchen.local";
    render("doc_address", x);
    x = d;
    x.mic = Mic::Listening;
    render("doc_mic_listening", x);
    x.mic = Mic::Heard;
    render("doc_mic_heard", x);
    {
        // Forecast mockups (not doc_ screens): BG + carbs absorbed - insulin acting, over the 2 h strip.
        ScreenState fc = d;
        fc.predictCurve = true;
        render("50_forecast_doc_main", fc);
        static TreatmentBuffer meal;
        meal = tb;
        Treatment m;
        m.epoch = NOW - 10 * 60;
        m.insulinCenti = 600;
        m.carbs = 60;
        meal.add(m);
        fc.treatments = &meal;
        fc.iobCenti = 410 + 600;
        render("52_forecast_meal_just_bolused", fc);
        fc.netBell = true;
        render("55_net_bell_meal_just_bolused", fc);
        fc.treatments = &tb;
        fc.iobCenti = 410;
        render("53_net_bell_doc_main", fc);
        // Late bolus: 60 g at 90 min ago, 6 u only 30 min ago. Carbs run ahead, then insulin catches up.
        static TreatmentBuffer late;
        late = tb;
        Treatment c;
        c.epoch = NOW - 90 * 60;
        c.carbs = 60;
        late.add(c);
        Treatment b;
        b.epoch = NOW - 30 * 60;
        b.insulinCenti = 600;
        late.add(b);
        fc.treatments = &late;
        fc.iobCenti = 760;
        render("56_net_bell_late_bolus", fc);
        fc.iobCenti = 990;  // too much insulin on board: the forecast dips under the low limit
        render("57_net_bell_heading_low", fc);
        fc.netBell = false;  // the original pink and blue bells, with the forecast line
        render("59_bells_heading_low", fc);
        // Late bolus sized for the carbs still to absorb (about 60% of 60 g is left after 90 min): 3.5 u.
        static TreatmentBuffer late2;
        late2 = tb;
        late2.add(c);
        Treatment b2;
        b2.epoch = NOW - 30 * 60;
        b2.insulinCenti = 350;
        late2.add(b2);
        fc.treatments = &late2;
        fc.iobCenti = 410 + 330;
        render("58_bells_late_bolus", fc);
        render("doc_forecast", fc);
        fc.treatments = &late;
        fc.iobCenti = 990;
        render("doc_forecast_low", fc);
    }

    // Getting old: 12 minutes (age turns orange), 23 minutes (stale), 75 minutes (value hidden).
    for (int age : {12, 23, 75}) {
        static ReadingBuffer old[3];
        static int n = 0;
        ReadingBuffer& o = old[n++];
        for (size_t i = 0; i < rb.size(); i++) {  // the same day, with the latest reading `age` minutes old
            Reading r = rb[i];
            r.epoch -= (age - 2) * 60;
            o.add(r);
        }
        ScreenState st = d;
        st.readings = &o;
        char name[32];
        snprintf(name, sizeof name, "doc_age_%02d", age);
        render(name, st);
    }

    ScreenState m;
    m.mode = ScreenMode::Setup;
    m.title = "Set up Gluroo Display";
    m.line1 = "Join WiFi  GlurooDisplay-1a2b3c";
    m.line2 = "password  k7m2p9xqhw";
    m.line3 = "then open http://10.42.0.1";
    render("doc_setup_hotspot", m);
    m.now = NOW;
    m.clockValid = true;
    m.hour = d.hour;
    m.minute = d.minute;
    m.title = "Add your Gluroo link";
    m.line1 = "Open  http://192.168.1.50";
    m.line2 = "or  http://grokbot-kitchen.local";
    m.line3 = "Setup: Gluroo URL + token";
    render("doc_setup_link", m);
    m.mode = ScreenMode::Connecting;
    m.title = "Connecting to WiFi";
    m.line1 = "HomeNetwork";
    m.line2 = "";
    m.line3 = "Hold the screen 6 s for setup";
    render("doc_connecting", m);
}

int main() {
    // Shaped like a real afternoon: high and drifting, a few correction boluses, one meal, basal steps.
    ReadingBuffer rising = series([](double t) { return 255 + 40 * sin(t * 5.5) + 20 * (1 - t); }, Trend::Flat, 8);
    TreatmentBuffer tb;
    const int boluses[][3] = {{330, 450, 45}, {300, 100, 0}, {240, 120, 0}, {236, 150, 0}, {165, 314, 30}, {70, 600, 60}, {64, 100, 20}, {150, 200, 0}, {113, 300, 0}, {88, 300, 0}, {70, 200, 0}, {20, 108, 0}};
    for (auto& b : boluses) {
        Treatment t;
        t.epoch = NOW - b[0] * 60;
        t.insulinCenti = b[1];
        t.carbs = b[2];
        tb.add(t);
    }
    BasalBuffer basal;
    const int rates[][2] = {{370, 220}, {300, 260}, {250, 180}, {200, 180}, {150, 180}, {120, 220}, {95, 220}, {60, 300}, {55, 243}, {30, 220}, {20, 247},
                            {12, 297}};
    for (auto& r : rates) basal.add({NOW - r[0] * 60, (uint16_t)r[1]});

    static uint16_t profile[48];
    for (int i = 0; i < 48; i++) profile[i] = i < 13 ? 220 : (i < 24 ? 180 : (i < 44 ? 220 : 210));
    ScreenState s = base(&rising);
    s.schedCenti = profile;
    s.treatments = &tb;
    s.basals = &basal;
    s.haveOnBoard = true;
    s.iobCenti = 82;
    s.cobGrams = 0;
    s.hour = 15;
    s.minute = 36;
    s.utcOffset = (int32_t)((15 * 3600 + 36 * 60) - NOW % 86400);
    s.limits.high = 180;
    s.isf = 35;
    s.carbRatio = 5;
    render("01_gluroo_graph", s);
    s.predictCurve = true;
    render("51_forecast_afternoon", s);
    s.netBell = true;
    render("54_net_bell_afternoon", s);
    s.netBell = false;
    s.predictCurve = false;
    s.carbRateCurve = false;
    render("01c_carbs_left_variant", s);
    s.carbRateCurve = true;
    s.estUnderClock = true;
    render("01b_est_under_clock", s);
    s.estUnderClock = false;
    s.view = View::LargeValue;
    render("02_large", s);

    ReadingBuffer falling = series([](double t) { return 62 + 110 * t; }, Trend::DoubleDown, 2);
    ScreenState f = s;
    f.view = View::ValueAndGraph;
    f.readings = &falling;
    render("03_low_double_down", f);

    // Widest header: 3-digit value, double arrow, "12:59 PM", 2-digit carbs.
    ReadingBuffer wide = series([](double t) { return 330 - 80 * t; }, Trend::DoubleUp, 1);
    ScreenState w = s;
    w.view = View::ValueAndGraph;
    w.readings = &wide;
    w.hour = 12;
    w.minute = 59;
    w.iobCenti = 1234;
    render("04_widest_header", w);
    BasalBuffer lateBasal;  // the pump's last upload was 77 minutes ago
    lateBasal.add({NOW - 120 * 60, 220});
    lateBasal.add({NOW - 77 * 60, 297});
    ScreenState lb = s;
    lb.estUnderClock = false;
    lb.view = View::ValueAndGraph;
    lb.basals = &lateBasal;
    render("09_basal_77m_old", lb);
    lb.predictCurve = true;  // pump data 77 minutes behind: no forecast line, no "est."
    render("55_forecast_pump_behind", lb);
    {  // the CGM off for over 6 hours: only the last reading is kept; boluses and basal still show
        static ReadingBuffer oneOld;
        Reading old;
        old.epoch = NOW - (7 * 60 + 12) * 60;
        old.mgdl = 192;
        old.trend = Trend::Flat;
        oneOld.add(old);
        ScreenState nb = s;
        nb.view = View::ValueAndGraph;
        nb.readings = &oneOld;
        nb.predictCurve = true;
        render("12_no_bg_7h", nb);
    }
    w.estUnderClock = true;
    render("04b_widest_est_under_clock", w);

    // Stale cases on the full display: 12 min (age warning), 23 min (NO NEW BG), 75 min (value hidden).
    for (int ageMin : {12, 23, 75}) {
        static ReadingBuffer rbs[3];
        static int n = 0;
        ReadingBuffer& rb = rbs[n++];
        rb = series([](double t) { return 240 + 30 * t; }, Trend::FortyFiveUp, ageMin);
        ScreenState st = s;
        st.view = View::ValueAndGraph;
        st.readings = &rb;
        char name[32];
        snprintf(name, sizeof name, "10_stale_%02dmin", ageMin);
        render(name, st);
        if (ageMin == 23) {
            st.view = View::LargeValue;
            render("11_stale_23min_large", st);
        }
    }
    ScreenState iobOld = s;  // fresh BG, but Gluroo's IOB could not be refreshed
    iobOld.view = View::ValueAndGraph;
    iobOld.onBoardStale = true;
    render("12_iob_not_refreshed", iobOld);

    ReadingBuffer old = series([](double t) { return 150 + 20 * t; }, Trend::Flat, 25);
    ScreenState o = base(&old);
    o.utcOffset = -6 * 3600;
    render("05_stale_no_treatments", o);

    ReadingBuffer high = series([](double t) { return 420 - 100 * t; }, Trend::SingleUp);
    ScreenState h = base(&high);
    h.basals = &basal;
    h.utcOffset = -6 * 3600;
    render("06_HIGH_graph", h);
    h.view = View::LargeValue;
    render("07_large_HIGH", h);

    // Proposal: effective insulin bell next to the carb bell. Scheduled basal from the pump profile:
    // 12a 2.2 / 6:30a 1.8 / 12p 2.2 / 5p 2.2 / 10p 2.1 (local half-hour slots).
    static uint16_t sched[48];
    for (int i = 0; i < 48; i++) sched[i] = i < 13 ? 220 : (i < 24 ? 180 : (i < 44 ? 220 : 210));
    ReadingBuffer steady = series([](double t) { return 130 + 15 * sin(t * 4); }, Trend::Flat, 2);
    for (int scenario = 0; scenario < 2; scenario++) {
        static TreatmentBuffer mt[2];
        static BasalBuffer mb[2];
        TreatmentBuffer& t = mt[scenario];
        BasalBuffer& b = mb[scenario];
        Treatment lunch;
        lunch.epoch = NOW - 300 * 60;
        lunch.carbs = 45;
        lunch.insulinCenti = 900;
        t.add(lunch);
        Treatment dinner;
        dinner.epoch = NOW - 20 * 60;
        dinner.carbs = 60;
        t.add(dinner);
        Treatment dose;
        dose.epoch = NOW - (scenario == 0 ? 20 : 40) * 60;  // at the meal, or 20 minutes before it
        dose.insulinCenti = 1200;
        t.add(dose);
        const int rates[][2] = {{380, 220}, {290, 300}, {250, 260}, {200, 180}, {150, 150}, {120, 220}, {60, 220}, {30, 260}};
        for (auto& r : rates) b.add({NOW - r[0] * 60, (uint16_t)r[1]});
        ScreenState e = s;
        e.view = View::ValueAndGraph;
        e.readings = &steady;
        e.treatments = &t;
        e.basals = &b;
        e.iobCenti = 1150;
        e.schedCenti = sched;
        e.insulinCurve = true;
        e.futureMinutes = 120;
        render(scenario == 0 ? "20_proposal_bolus_at_meal" : "21_proposal_prebolus_20min", e);
        if (scenario == 0) {
            e.futureMinutes = 0;
            render("22_proposal_no_future_strip", e);
            e.futureMinutes = 120;
        }
        // C: insulin 4 h bell (peak 75), carbs peak at 60 min.
        ScreenState c = e;
        c.carbPeakMin = 60;
        render(scenario == 0 ? "23_C_bolus_at_meal" : "24_C_prebolus_20min", c);
        // D: carbs peak 2 h, a slower insulin curve (5.5 h, peak 130 min).
        ScreenState d = e;
        d.insulinDiaMin = 330;
        d.insulinPeakMin = 130;  // the curve needs action time >= 2.5 x peak
        render(scenario == 0 ? "25_D_bolus_at_meal" : "26_D_prebolus_20min", d);
    }

    // Touch features: 12 h / 24 h windows, bells switched off from the pill, looking back a window.
    {
        static ReadingBuffer day;  // 30 hours, a reading every 3 minutes
        for (int i = 600; i >= 0; i--) {
            const double t = i * 3 / 60.0;  // hours ago
            day.add({NOW - 120 - i * 180, (int16_t)lround(150 + 70 * sin(t / 3.1) + 25 * sin(t * 1.7)), Trend::Flat});
        }
        static TreatmentBuffer dt;
        static BasalBuffer db;
        const int meals[][3] = {{1680, 1000, 60}, {1500, 300, 0}, {1260, 700, 45}, {1000, 200, 0}, {900, 900, 70},
                                {700, 150, 0}, {560, 400, 30}, {450, 0, 15}, {330, 450, 45}, {240, 120, 0},
                                {165, 314, 30}, {70, 600, 60}, {64, 100, 20}, {20, 108, 0}};
        for (auto& mm : meals) {
            Treatment t;
            t.epoch = NOW - mm[0] * 60;
            t.insulinCenti = mm[1];
            t.carbs = mm[2];
            dt.add(t);
        }
        for (int m = 1800; m > 0; m -= 25) db.add({NOW - m * 60, (uint16_t)(180 + (m * 37 % 120))});
        ScreenState d = s;
        d.view = View::ValueAndGraph;
        d.readings = &day;
        d.treatments = &dt;
        d.basals = &db;
        d.windowSeconds = 12 * 3600;
        render("30_window_12h", d);
        d.windowSeconds = 24 * 3600;
        render("31_window_24h", d);
        d.windowSeconds = 6 * 3600;
        d.showCarbs = false;
        render("32_ac_off", d);
        d.showCarbs = true;
        d.showInsulin = false;
        render("33_iob_off", d);
        d.showCarbs = false;
        render("34_both_off", d);
        d.showCarbs = d.showInsulin = true;
        // Swiped right once: the 6 hours before the live window, from the history buffers.
        d.viewEnd = NOW - 6 * 3600;
        d.graphReadings = &day;
        d.graphTreatments = &dt;
        d.graphBasals = &db;
        render("35_back_6h", d);
        d.windowSeconds = 24 * 3600;
        d.viewEnd = NOW - 24 * 3600;
        d.history = HistoryState::Loading;
        render("36_back_24h_loading", d);
        d.history = HistoryState::Ready;
        render("37_back_24h", d);
    }

    // Gluroo lost the sensor at 14:51 and re-posted "274" every ~15 minutes since, the latest 13 minutes
    // ago (a pattern seen in real Gluroo data). The display must show the real age (2 h 20 m), not 13 minutes.
    {
        static ReadingBuffer fr;
        int64_t t = NOW - 141 * 60;  // the last real reading
        for (int i = 60; i > 0; i--) {
            const int64_t at = t - i * 300;
            fr.add({at, (int16_t)(274 + i), Trend::Flat});
            fr.add({at + 5, (int16_t)(274 + i), Trend::Flat});  // the second copy seconds later
        }
        fr.add({t, 274, Trend::Flat});
        fr.add({t + 5, 274, Trend::Flat});
        for (int m : {130, 118, 105, 87, 72, 57, 43, 28, 13}) fr.add({NOW - m * 60, 274, Trend::Flat});
        const size_t before = fr.size();
        const size_t dropped = fr.dropReposts();
        printf("re-posts: %u of %u dropped, latest now %lld min old (expect 9 dropped, 141 min)\n", (unsigned)dropped,
               (unsigned)before, (long long)((NOW - fr.latest().epoch) / 60));
        // A real flat stretch (same value 3 readings running, 5 minutes apart) must stay.
        static ReadingBuffer flat;
        for (int i = 6; i >= 0; i--) flat.add({NOW - 120 - i * 300, (int16_t)(i < 3 ? 150 : 150 + i), Trend::Flat});
        printf("real flat stretch: %u dropped (expect 0)\n", (unsigned)flat.dropReposts());
        ScreenState f = s;
        f.view = View::ValueAndGraph;
        f.readings = &fr;
        render("40_gluroo_reposts_dropped", f);
        ScreenState info = s;  // tapped the clock
        info.view = View::ValueAndGraph;
        info.infoLine1 = "http://192.168.1.50";
        info.infoLine2 = "grokbot-kitchen.local";
        render("41_clock_tapped_address", info);
    }

    renderDocs();

    ScreenState m;
    m.mode = ScreenMode::Setup;
    m.title = "Set up Gluroo Display";
    m.line1 = "Join WiFi  GlurooDisplay-1a2b3c";
    m.line2 = "password  k7m2p9xqhw";
    m.line3 = "then open http://10.42.0.1";
    render("08_setup", m);
    return 0;
}
