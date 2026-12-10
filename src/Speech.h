// What the display says when asked: the sentence as a list of clips (src/VoiceClips.h). It follows the screen's
// rules, so speech never makes old data sound current. Shared by the firmware and the host preview.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "Glucose.h"
#include "VoiceClips.h"

namespace speech {

constexpr size_t MAX_CLIPS = 32;
constexpr Clip PAUSE = Clip::Count;  // a sentence break

struct Sentence {
    Clip clips[MAX_CLIPS];
    size_t count = 0;
    void add(Clip c) {
        if (count < MAX_CLIPS) clips[count++] = c;
    }
};

// 0-499 as words: "one hundred and fifty-eight".
inline void addNumber(Sentence& s, int n) {
    if (n < 0) n = 0;
    if (n >= 500) n = 499;
    if (n < 100) {
        s.add((Clip)((int)Clip::N0 + n));
    } else if (n % 100 == 0) {
        s.add((Clip)((int)Clip::H1 + n / 100 - 1));
    } else if (n < 400) {
        s.add((Clip)((int)Clip::H1_AND + n / 100 - 1));
        s.add((Clip)((int)Clip::N0 + n % 100));
    } else {  // 401-499 never happens for BG (401 is "HIGH"); say the hundreds and the rest
        s.add(Clip::H4);
        s.add((Clip)((int)Clip::N0 + n % 100));
    }
}

// Tenths as "four point one".
inline void addTenths(Sentence& s, int tenths) {
    addNumber(s, tenths / 10);
    s.add(Clip::POINT);
    s.add((Clip)((int)Clip::N0 + tenths % 10));
}

inline void addGlucose(Sentence& s, int mgdl, Units units) {
    if (mgdl <= 39) {
        s.add(Clip::UNDER_40);
    } else if (mgdl >= 401) {
        s.add(Clip::OVER_400);
    } else if (units == Units::MmolL) {
        addTenths(s, (mgdl * 10 + 9) / 18);  // the same rounding as the screen
    } else {
        addNumber(s, mgdl);
    }
}

inline bool addTrend(Sentence& s, Trend t) {
    switch (t) {
        case Trend::DoubleUp: s.add(Clip::RISING_FAST); return true;
        case Trend::SingleUp: s.add(Clip::TREND_RISING); return true;
        case Trend::FortyFiveUp: s.add(Clip::RISING_SLOWLY); return true;
        case Trend::Flat: s.add(Clip::STEADY); return true;
        case Trend::FortyFiveDown: s.add(Clip::FALLING_SLOWLY); return true;
        case Trend::SingleDown: s.add(Clip::TREND_FALLING); return true;
        case Trend::DoubleDown: s.add(Clip::FALLING_FAST); return true;
        default: return false;
    }
}

struct Facts {
    bool haveReading = false;
    int mgdl = 0;
    Trend trend = Trend::None;
    int ageMinutes = 0;
    int staleMinutes = 15;   // the screen's "NO NEW BG" limit
    Units units = Units::MgDl;
    bool fetchProblem = false;  // the last fetch from Gluroo failed
    bool haveIob = false;       // Gluroo sent an IOB
    bool iobStale = false;
    int iobCenti = 0;
};

// "Blood sugar 158, rising slowly. 3 minutes ago."
inline void addGlucoseSentence(Sentence& s, const Facts& f) {
    if (!f.haveReading) {
        s.add(Clip::NO_READING_YET);
    } else if (f.ageMinutes >= 60) {  // the screen hides the number: so does speech
        s.add(Clip::NO_NEW_READING_FOR);
        s.add(Clip::OVER_AN_HOUR);
    } else if (f.ageMinutes >= f.staleMinutes) {
        s.add(Clip::NO_NEW_READING_FOR);
        addNumber(s, f.ageMinutes);
        s.add(Clip::MINUTES);
        s.add(PAUSE);
        s.add(Clip::LAST_BLOOD_SUGAR);
        addGlucose(s, f.mgdl, f.units);
    } else {
        s.add(Clip::BLOOD_SUGAR);
        addGlucose(s, f.mgdl, f.units);
        addTrend(s, f.trend);
        s.add(PAUSE);
        if (f.ageMinutes <= 0) {
            s.add(Clip::JUST_NOW);
        } else {
            addNumber(s, f.ageMinutes);
            s.add(f.ageMinutes == 1 ? Clip::MINUTE_AGO : Clip::MINUTES_AGO);
        }
    }
    if (f.fetchProblem && (!f.haveReading || f.ageMinutes >= f.staleMinutes)) {
        s.add(PAUSE);
        s.add(Clip::CANT_REACH_GLUROO);
    }
}

// "4.1 units of insulin on board."
inline void addInsulinSentence(Sentence& s, const Facts& f) {
    if (!f.haveIob) {
        s.add(Clip::NO_INSULIN_DATA);
    } else if (f.iobStale) {
        s.add(Clip::INSULIN_OUT_OF_DATE);
    } else {
        const int tenths = (f.iobCenti + 5) / 10;
        if (tenths <= 0) {
            s.add(Clip::NO_INSULIN);
        } else {
            if (tenths % 10 == 0) addNumber(s, tenths / 10);  // "four units", not "four point zero"
            else addTenths(s, tenths);
            s.add(tenths == 10 ? Clip::UNIT_OF_INSULIN : Clip::UNITS_OF_INSULIN);
        }
    }
}

// Tapping the clock: glucose, then insulin.
inline Sentence bgAndInsulin(const Facts& f) {
    Sentence s;
    addGlucoseSentence(s, f);
    s.add(PAUSE);
    addInsulinSentence(s, f);
    return s;
}

}  // namespace speech
