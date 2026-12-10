// Host preview of the spoken answers: builds sentences with src/Speech.h and joins the clips from
// src/voice/voice.bin exactly as the firmware does (src/Audio.cpp), into build/say_*.wav.
#include <cstdio>
#include <cstring>
#include <vector>

#include "Adpcm.h"
#include "Speech.h"

static std::vector<uint8_t> bin;
static constexpr int RATE = 16000, WORD_GAP_MS = 70, SENTENCE_GAP_MS = 380;

static void silence(std::vector<int16_t>& out, int ms) { out.insert(out.end(), RATE * ms / 1000, 0); }

static void clip(std::vector<int16_t>& out, Clip c) {
    const uint8_t* e = bin.data() + 8 + 8 * (int)c;
    uint32_t off, n;
    memcpy(&off, e, 4);
    memcpy(&n, e + 4, 4);
    adpcm::Decoder d;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t b = bin[off + i / 2];
        out.push_back(d.next((i & 1) ? (b >> 4) : (b & 0x0F)));
    }
}

static void writeWav(const char* name, const speech::Sentence& s) {
    std::vector<int16_t> pcm;
    silence(pcm, 60);
    for (size_t k = 0; k < s.count; k++) {
        if (s.clips[k] == speech::PAUSE) {
            silence(pcm, SENTENCE_GAP_MS - WORD_GAP_MS);
            continue;
        }
        clip(pcm, s.clips[k]);
        silence(pcm, WORD_GAP_MS);
    }
    char path[96];
    snprintf(path, sizeof path, "build/say_%s.wav", name);
    FILE* f = fopen(path, "wb");
    const uint32_t data = pcm.size() * 2, riff = 36 + data, fmt = 16, rate = RATE, bps = RATE * 2;
    const uint16_t pcmfmt = 1, ch = 1, align = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcmfmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&bps, 4, 1, f);
    fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(pcm.data(), 2, pcm.size(), f);
    fclose(f);
    printf("%-16s %4.1f s, %2u clips\n", path + 6, pcm.size() / (double)RATE, (unsigned)s.count);
}

int main() {
    FILE* f = fopen("../../src/voice/voice.bin", "rb");
    if (!f) { fprintf(stderr, "no src/voice/voice.bin: run tools/voice/make_voice.py\n"); return 1; }
    int c;
    while ((c = fgetc(f)) != EOF) bin.push_back((uint8_t)c);
    fclose(f);

    speech::Facts f0;
    f0.haveReading = true; f0.mgdl = 158; f0.trend = Trend::FortyFiveUp; f0.ageMinutes = 3;
    f0.haveIob = true; f0.iobCenti = 410;
    writeWav("normal", speech::bgAndInsulin(f0));

    speech::Facts a = f0; a.mgdl = 64; a.trend = Trend::SingleDown; a.ageMinutes = 1; a.iobCenti = 100;
    writeWav("low_falling", speech::bgAndInsulin(a));

    speech::Facts b = f0; b.mgdl = 312; b.trend = Trend::DoubleUp; b.ageMinutes = 0; b.iobCenti = 0;
    writeWav("high_no_iob", speech::bgAndInsulin(b));

    speech::Facts st = f0; st.ageMinutes = 40; st.fetchProblem = false; st.iobStale = true;
    writeWav("stale_40min", speech::bgAndInsulin(st));

    speech::Facts h = f0; h.ageMinutes = 95; h.fetchProblem = true; h.haveIob = false;
    writeWav("over_an_hour", speech::bgAndInsulin(h));

    speech::Facts m = f0; m.units = Units::MmolL; m.mgdl = 100; m.trend = Trend::Flat; m.iobCenti = 1250;
    writeWav("mmol_steady", speech::bgAndInsulin(m));

    // Every number 0-400, to listen through once.
    speech::Sentence all;
    for (int n : {0, 7, 13, 20, 58, 99, 100, 101, 158, 200, 250, 342, 400}) { speech::addNumber(all, n); all.add(speech::PAUSE); }
    writeWav("numbers", all);
    return 0;
}
