#include "Voice.h"

#include <time.h>

#include <atomic>

#include "Adpcm.h"
#include "Audio.h"
#include "Config.h"

extern const uint8_t voice_bin_start[] asm("_binary_src_voice_voice_bin_start");

namespace voice {
namespace {

constexpr int WORD_GAP_MS = 70, SENTENCE_GAP_MS = 380;
constexpr int LEAD_MS = 80;  // the amplifier wakes before the first word
bool ready = false;
std::atomic<bool> active{false};  // set from the loop (clock) or Grok's task (its tool)
std::atomic<uint32_t> endPos{0};  // the audio queue position where the read-out ends

void silence(int ms) {
    static const int16_t zeros[160] = {0};
    for (int n = audio::RATE * ms / 1000; n > 0; n -= 160) audio::play(zeros, n < 160 ? n : 160);
}

void clip(Clip c) {
    const uint8_t* bin = voice_bin_start;
    const uint16_t count = bin[4] | (bin[5] << 8);
    if ((int)c >= count) return;
    const uint8_t* entry = bin + 8 + 8 * (int)c;
    const uint32_t offset = entry[0] | (entry[1] << 8) | (entry[2] << 16) | ((uint32_t)entry[3] << 24);
    const uint32_t samples = entry[4] | (entry[5] << 8) | (entry[6] << 16) | ((uint32_t)entry[7] << 24);
    const uint8_t* data = bin + offset;
    adpcm::Decoder d;
    int16_t buf[256];
    for (uint32_t i = 0; i < samples;) {
        int n = 0;
        for (; n < 256 && i < samples; n++, i++) {
            const uint8_t b = data[i / 2];
            buf[n] = d.next((i & 1) ? (b >> 4) : (b & 0x0F));
        }
        audio::play(buf, n);
    }
}

}  // namespace

bool begin() {
    ready = memcmp(voice_bin_start, "GDV1", 4) == 0;
    return ready;
}

speech::Facts facts(const glucose::Data& d) {
    speech::Facts f;
    const int64_t now = (int64_t)time(nullptr);
    f.haveReading = !d.readings.empty() && now > 1700000000;
    if (f.haveReading) {
        const Reading& r = d.readings.latest();
        f.mgdl = r.mgdl;
        f.trend = r.trend;
        const int64_t age = now - r.epoch;
        f.ageMinutes = age < 0 ? 0 : (int)(age / 60);
    }
    f.staleMinutes = config.staleMinutes;
    f.units = config.units;
    f.fetchProblem = d.haveResult && d.result != gluroo::Result::Ok;
    f.haveIob = config.treatmentsOn() && d.onBoardIob != gluroo::NO_VALUE;
    f.iobStale = f.haveIob && millis() - d.onBoardMs > 10 * 60 * 1000UL;
    f.iobCenti = d.onBoardIob;
    return f;
}

bool sayGlucose(const glucose::Data& d, String* what, bool inConversation) {
    if (!ready || config.volume == 0 || (!inConversation && audio::playing())) return false;
    const speech::Facts f = facts(d);
    const speech::Sentence s = speech::bgAndInsulin(f);
    silence(LEAD_MS);
    for (size_t k = 0; k < s.count; k++) {
        if (s.clips[k] == speech::PAUSE) {
            silence(SENTENCE_GAP_MS - WORD_GAP_MS);
            continue;
        }
        clip(s.clips[k]);
        silence(WORD_GAP_MS);
    }
    endPos = audio::queuedPos();
    active = true;
    char line[96];
    snprintf(line, sizeof line, "%u clips (BG %d, %d min old, IOB %d)", (unsigned)s.count, f.mgdl, f.ageMinutes,
             f.iobCenti);
    Serial.printf("[voice] speaking %s\n", line);
    if (what) *what = line;
    return true;
}

bool speaking() {
    if (active && (int32_t)(audio::playedPos() - endPos) >= 0) active = false;
    return active;
}

void stop() {
    if (!speaking()) return;
    audio::stop();
    active = false;
}

}  // namespace voice
