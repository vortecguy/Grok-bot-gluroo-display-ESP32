#include "GlucoseTools.h"

#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <time.h>

#include <new>

#include "Config.h"
#include "GlucoseFeed.h"
#include "Voice.h"

namespace glucosetools {
namespace {

glucose::Data* data = nullptr;  // the tools' own copy (they run in Grok's task)
uint32_t seen = 0;

const char* trendWords(Trend t) {
    switch (t) {
        case Trend::DoubleUp: return "rising fast";
        case Trend::SingleUp: return "rising";
        case Trend::FortyFiveUp: return "rising slowly";
        case Trend::Flat: return "steady";
        case Trend::FortyFiveDown: return "falling slowly";
        case Trend::SingleDown: return "falling";
        case Trend::DoubleDown: return "falling fast";
        default: return "unknown";
    }
}

const char* rangeWords(int mgdl, const Limits& l) {
    if (mgdl < l.urgentLow) return "urgently low (below the urgent low limit)";
    if (mgdl < l.low) return "low (below the low target)";
    if (mgdl > l.urgentHigh) return "urgently high (above the urgent high limit)";
    if (mgdl > l.high) return "high (above the high target)";
    return "in range";
}

String status() {
    glucose::take(*data, seen);
    const glucose::Data& d = *data;
    JsonDocument j;
    const int64_t now = (int64_t)time(nullptr);
    if (!d.haveResult) {
        j["reading"] = "loading: the device has just started fetching; ask again in a moment";
    } else if (d.readings.empty() || now < 1700000000) {
        j["reading"] = "none yet";
        if (d.haveResult && d.result != gluroo::Result::Ok) j["problem"] = glucose::describe(d);
    } else {
        const Reading& r = d.readings.latest();
        const int age = (int)((now - r.epoch) / 60);
        j["minutes_old"] = age < 0 ? 0 : age;
        if (age >= config.staleMinutes) {
            j["reading"] = "stale";
            j["note"] = "No new reading for a while. Don't describe the current glucose as known; say the reading "
                        "is old and the sensor or phone may be out of range.";
        } else {
            j["reading"] = "current";
            j["range"] = rangeWords(r.mgdl, config.limits);
            j["trend"] = trendWords(r.trend);
        }
    }
    const speech::Facts f = voice::facts(d);
    if (f.haveIob) {
        char iob[12];
        snprintf(iob, sizeof iob, "%d.%02d", f.iobCenti / 100, abs(f.iobCenti % 100));
        j["insulin_on_board_units"] = iob;
        if (f.iobStale) j["insulin_on_board_note"] = "not updated for over 10 minutes";
    }
    if (config.treatmentsOn() && d.haveTreatments && now > 1700000000) {
        int grams = 0;
        int64_t last = 0;
        for (size_t i = 0; i < d.treatments.size(); i++) {
            const Treatment& t = d.treatments[i];
            if (t.carbs && t.epoch > now - 3 * 3600) {
                grams += t.carbs;
                last = t.epoch;
            }
        }
        j["carbs_logged_last_3_hours_grams"] = grams;
        if (last) j["minutes_since_last_carbs"] = (int)((now - last) / 60);
    }
    j["rules"] = "The glucose number is not given to you on purpose: never say or guess a glucose value. To tell "
                 "the user the number, call say_glucose. This is not a medical device: give no dosing or treatment "
                 "advice, and for anything urgent tell them to check their meter and their CGM and pump apps.";
    String out;
    serializeJson(j, out);
    return out;
}

String result(const String& msg) {
    JsonDocument d;
    d["result"] = msg;
    String s;
    serializeJson(d, s);
    return s;
}

}  // namespace

void begin() {
    if (void* m = heap_caps_malloc(sizeof(glucose::Data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))
        data = new (m) glucose::Data();
}

String functionsJson() {
    if (!data || !glucose::configured()) return String();
    // "Let Grok see a glucose summary" off: only the read-out, which plays on the device and tells Grok nothing.
    if (!config.grokSeesGlucose)
        return R"JSON(,
{"type":"function","name":"say_glucose","description":"The device reads out the user's glucose (the number, trend, how old it is and insulin on board) in a recorded voice, straight from the data. You are given no glucose information at all. Use it whenever the user asks about their glucose, BG, sugar, number or how it is going. After calling it, say nothing about glucose.","parameters":{"type":"object","properties":{}}})JSON";
    return R"JSON(,
{"type":"function","name":"glucose","description":"The user's glucose situation from their CGM (through Gluroo or Dexcom Share): whether the latest reading is current or stale, its range against the user's targets, the trend, and with Gluroo insulin on board and carbs logged. Use it when the user asks how their glucose or sugar is doing, or anything that depends on it. It never contains the glucose number.","parameters":{"type":"object","properties":{}}},
{"type":"function","name":"say_glucose","description":"The device reads out the latest glucose number, trend, age and insulin on board in a recorded voice, straight from the data. Use it whenever the user asks for their glucose, BG, sugar or number. Don't say the number yourself: after calling it, say nothing more about the numbers.","parameters":{"type":"object","properties":{}}})JSON";
}

String instructions() {
    if (!data || !glucose::configured()) return String();
    if (!config.grokSeesGlucose)
        return " This device also shows the user's glucose from their CGM on its screen. You are given no glucose "
               "information, on purpose: it stays on the device. Whenever the user asks about their glucose, BG, "
               "sugar, number or how it is going, call say_glucose and let the device read it out; never say or "
               "guess anything about their glucose yourself. This is a hobby project, not a medical device: give no "
               "insulin, dosing or treatment advice, and for anything urgent tell them to check their meter and "
               "their CGM and pump apps.";
    return " This device also shows the user's glucose from their CGM (through Gluroo or Dexcom Share) on its screen. You never "
           "know the glucose number and must never say or guess one: when the user asks for their glucose, BG, "
           "sugar or number, call say_glucose and let the device read it out. Use the glucose tool for how it is "
           "going (range, trend, how old the reading is, insulin on board). This is a hobby project, not a medical "
           "device: give no insulin, dosing or treatment advice, and for anything urgent tell them to check their "
           "meter and their CGM and pump apps.";
}

bool call(const String& name, const String& args, String& r) {
    (void)args;
    if (!data) return false;
    if (name == "glucose") {
        // Not offered when off; refused anyway, so the summary can't reach xAI by a stale tool list.
        r = config.grokSeesGlucose ? status() : result("Not available. Call say_glucose instead.");
        return true;
    }
    if (name == "say_glucose") {
        glucose::take(*data, seen);
        String what;
        // Queued now, ahead of Grok's reply, which plays after it.
        if (voice::sayGlucose(*data, &what, true))
            r = result("The device is reading the numbers out now in a recorded voice, before your reply. Reply with "
                       "two or three words at most, such as 'There you go.', and nothing about the numbers.");
        else
            r = result("The read-out isn't available right now (the speaker volume may be 0). Say you can't read "
                       "the number out at the moment and suggest looking at the screen.");
        return true;
    }
    return false;
}

}  // namespace glucosetools
