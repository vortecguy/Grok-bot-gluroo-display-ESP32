// The two screens together: the glucose screen with Grok's microphone states, and Grok's screen with the BG badge.
// Made-up readings only: make -C test/host combined
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

#include <cmath>
#include <cstdio>
#include <string>

#include "Render.h"
#include "Ui.h"

static const int64_t NOW = 1795430000;

static void save(const std::string& name, GFXcanvas16& c) {
    const std::string path = "build/" + name + ".ppm";
    FILE* f = fopen(path.c_str(), "wb");
    fprintf(f, "P6\n480 320\n255\n");
    for (int i = 0; i < 480 * 320; i++) {
        const uint16_t px = c.getBuffer()[i];
        const uint8_t rgb[3] = {(uint8_t)(((px >> 11) & 0x1F) * 255 / 31), (uint8_t)(((px >> 5) & 0x3F) * 255 / 63),
                                (uint8_t)((px & 0x1F) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("wrote %s\n", path.c_str());
}

static ReadingBuffer series(int last, Trend trend, int ageMin) {
    ReadingBuffer rb;
    for (int i = 72; i >= 0; i--) {
        const int v = (int)lround(last - i * 0.6 + 12 * sin(i / 9.0));
        rb.add({NOW - ageMin * 60 - i * 300, (int16_t)(i == 0 ? last : v), i == 0 ? trend : Trend::Flat});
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

static void glucose(const char* name, Mic mic, bool update = false) {
    static ReadingBuffer rb = series(142, Trend::FortyFiveUp, 3);
    ScreenState s = base(&rb);
    s.mic = mic;
    GFXcanvas16 c(480, 320);
    U8G2_FOR_ADAFRUIT_GFX u8;
    renderScreen(c, u8, s);
    const HitBox& m = lastHitAreas().mic;
    c.drawRect(m.x0, m.y0, m.x1 - m.x0 + 1, m.y1 - m.y0 + 1, 0x07E0);  // the tap area, outlined for the check
    if (update) ui::drawUpdateBox(c, u8, "Updating to v0.3.4", "Restarting to install it in 27 s");
    save(name, c);
}

static void grokWithBadge(const char* name, int mgdl, Trend trend, int ageMin, Units units = Units::MgDl,
                          ui::Agent agent = ui::Agent::Listening, bool update = false) {
    ReadingBuffer rb = series(mgdl, trend, ageMin);
    ScreenState s = base(&rb);
    s.units = units;
    ui::View v;
    v.screen = ui::Screen::Main;
    v.agent = agent;
    v.mic = ui::Mic::Live;
    v.name = "Grok";
    v.status = "Listening...";
    v.clock = "2:35 PM";
    v.timers = "pasta 7:42";
    GFXcanvas16 c(480, 320);
    U8G2_FOR_ADAFRUIT_GFX u8;
    u8.begin(c);
    ui::draw(c, u8, v, 1234);
    drawBgBadge(c, u8, s, 0, 104, 112);
    c.drawRect(0, 104, 112, BADGE_H, 0x2104);  // the badge's box, for the check
    if (update) ui::drawUpdateBox(c, u8, "Updating to v0.3.4", "Restarting to install it in 27 s");
    save(name, c);
}

int main() {
    glucose("c01_glucose_mic_gray", Mic::Listening);
    glucose("c02_glucose_mic_heard", Mic::Heard);
    glucose("c03_glucose_mic_muted", Mic::Muted);
    grokWithBadge("c10_badge_in_range", 142, Trend::FortyFiveUp, 3);
    grokWithBadge("c11_badge_high_double_up", 287, Trend::DoubleUp, 1, Units::MgDl, ui::Agent::Speaking);
    grokWithBadge("c12_badge_low_falling", 64, Trend::SingleDown, 2);
    grokWithBadge("c13_badge_age_warning", 118, Trend::Flat, 12);
    grokWithBadge("c14_badge_stale", 118, Trend::Flat, 23);
    grokWithBadge("c15_badge_hidden", 118, Trend::Flat, 75);
    grokWithBadge("c16_badge_mmol", 205, Trend::FortyFiveDown, 4, Units::MmolL);
    grokWithBadge("c17_badge_low_word", 39, Trend::SingleDown, 2);
    // The box an update shows for 30 s before it restarts to install, over either screen.
    glucose("c20_update_over_glucose", Mic::Listening, true);
    grokWithBadge("c21_update_over_grok", 142, Trend::FortyFiveUp, 3, Units::MgDl, ui::Agent::Idle, true);
}
