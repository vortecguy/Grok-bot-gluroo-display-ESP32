#include "GlucoseFeed.h"

#include <WiFi.h>
#include <esp_heap_caps.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <new>

#include "Background.h"
#include "Config.h"
#include "Dexcom.h"
#include "Grok.h"
#include "NetLock.h"

namespace glucose {
namespace {

constexpr uint32_t RETRY_MS = 60 * 1000UL;
constexpr uint32_t FULL_REFRESH_MS = 30 * 60 * 1000UL;
constexpr uint32_t TREATMENTS_MS = 5 * 60 * 1000UL;
constexpr int64_t READING_INTERVAL = 5 * 60;
constexpr int64_t READING_DELAY = 25;               // Gluroo publishes a little after the sensor reading
constexpr int64_t LOOKBACK_SECONDS = 6 * 3600;      // bells at the graph's left edge need the hours before it

SemaphoreHandle_t lock = nullptr;
// Settings, under lock: the parts of Config the fetch uses.
Config source;
bool treatmentsOn = true;
bool dropData = false;  // the source changed: start again
bool retry = false;     // the settings were saved: try again even after a rejected token
std::atomic<uint8_t> windowHours{6};
std::atomic<bool> fetchNow{false};
uint32_t sourceVersion = 1;  // under lock: +1 when the source settings are saved
TaskHandle_t task = nullptr;

// The task sleeps until its next fetch is due; anything that needs it sooner wakes it.
void wake() {
    if (task) xTaskNotifyGive(task);
}
// The published copy, under lock.
Data* shared = nullptr;
uint32_t version = 1;
String lastStatus = "not set up";
// Looking back, under lock: what is wanted, and the last result.
int64_t histWantEnd = 0, histWantWindow = 0;
uint32_t histWantId = 0;
History* histShared = nullptr;
uint32_t histVersion = 1;
// The task's own.
History* histWork = nullptr;
uint32_t histDoneId = 0;
Data* work = nullptr;
uint32_t lastFullFetchMs = 0, lastTreatmentsMs = 0;
int64_t treatmentsWindow = 0;  // seconds the last treatments fetch covered
bool reloadAfterGap = false;  // the first reading after a gap: reload the window for any filled-in readings

struct Lock {
    Lock() { xSemaphoreTake(lock, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(lock); }
};

int64_t utcNow() { return (int64_t)time(nullptr); }

template <typename T>
T* inPsram() {
    void* p = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? new (p) T() : nullptr;
}

void publish(const String& st) {
    Lock l;
    *shared = *work;
    version++;
    lastStatus = st;
}

bool isDexcom(const Config& src) { return src.source == GlucoseSource::Dexcom; }

// The latest readings into `out`: `count` from Nightscout, or the last `minutes` from Dexcom.
gluroo::Result fetchReadings(const Config& src, int count, int minutes, ReadingBuffer& out) {
    if (isDexcom(src)) return dexcom::fetch(src.dexUser, src.dexPass, src.dexOutsideUs, minutes, count, out);
    return gluroo::fetchEntries(src, count, out);
}

int lastHttpStatus(const Config& src) { return isDexcom(src) ? dexcom::lastHttpStatus() : gluroo::lastHttpStatus(); }

// One round, as gluroo-display's fetch(). Returns how long until the next.
uint32_t fetch(const Config& src, bool treatments) {
    Data& d = *work;
    const uint32_t nowMs = millis();
    const int64_t window = (int64_t)windowHours.load() * 3600;
    const bool full = d.readings.empty() || nowMs - lastFullFetchMs > FULL_REFRESH_MS || d.entriesWindow < window ||
                      reloadAfterGap;
    const int64_t latestBefore = d.readings.empty() ? 0 : d.readings.latest().epoch;
    const bool inGap = latestBefore != 0 && utcNow() - latestBefore > 10 * 60;
    // ~125 readings per 6 hours from Gluroo, with room to spare.
    const int fullCount = std::min((int)MAX_READINGS, windowHours.load() * 25 + 10);
    gluroo::Result r;
    size_t reposts = 0;
    bool newReading = false;
    {
        net::Guard g;
        r = fetchReadings(src, full ? fullCount : 6, full ? (int)(window / 60) + 10 : 30, d.readings);
        reposts = d.readings.dropReposts();  // never let a re-posted old value pass as new
        newReading = r == gluroo::Result::Ok && !d.readings.empty() && d.readings.latest().epoch != latestBefore;
        if (r == gluroo::Result::Ok && full) {
            lastFullFetchMs = nowMs;
            d.entriesWindow = window;
            reloadAfterGap = false;
        }
        // Data is flowing again after a gap (the phone came back in range and uploaded its backlog).
        if (newReading && inGap && !full) reloadAfterGap = true;
        if (r == gluroo::Result::Ok && treatments &&
            (newReading || !d.haveTreatments || nowMs - lastTreatmentsMs > TREATMENTS_MS || treatmentsWindow < window)) {
            const gluroo::Result t =
                gluroo::fetchTreatments(src, utcNow() - window - LOOKBACK_SECONDS, d.treatments, d.basals);
            if (t == gluroo::Result::Ok) {
                d.haveTreatments = true;
                lastTreatmentsMs = nowMs;
                treatmentsWindow = window;
            }
            int iob = gluroo::NO_VALUE, cob = gluroo::NO_VALUE;
            if (gluroo::fetchOnBoard(src, iob, cob) == gluroo::Result::Ok) {
                d.onBoardIob = iob;
                d.onBoardCob = cob;
                d.onBoardMs = millis();
            }
        }
    }
    d.readings.dropOlderThan(utcNow() - window - 600);
    d.result = r;
    d.source = src.source;
    d.haveResult = true;
    if (r == gluroo::Result::BadToken) d.tokenRejected = true;

    char st[240];
    snprintf(st, sizeof st,
             "%s (HTTP %d), %u readings (latest %d min old, %u re-posts dropped), %u treatments, %u basals, iob %d; "
             "internal RAM %u free, largest block %u, task stack %u unused",
             describe(d), lastHttpStatus(src), (unsigned)d.readings.size(),
             d.readings.empty() ? -1 : (int)((utcNow() - d.readings.latest().epoch) / 60), (unsigned)reposts,
             (unsigned)d.treatments.size(), (unsigned)d.basals.size(), d.onBoardIob,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    Serial.printf("[glucose] %s\n", st);
    publish(st);

    // Next fetch: just after the next expected reading, or a minute from now.
    uint32_t wait = RETRY_MS;
    if (r == gluroo::Result::Ok && !d.readings.empty()) {
        const int64_t due = d.readings.latest().epoch + READING_INTERVAL + READING_DELAY - utcNow();
        if (due > 30 && due < READING_INTERVAL + READING_DELAY) wait = (uint32_t)due * 1000UL;
        if (due <= 30 && due > -60) wait = 30 * 1000UL;
    }
    if (reloadAfterGap) wait = 2000;
    return wait;
}

// The window being looked back at: readings in it, treatments from 6 hours before it.
void fetchHistory(const Config& src, bool treatments, int64_t end, int64_t window) {
    History& h = *histWork;
    h.readings.clear();
    h.treatments.clear();
    h.basals.clear();
    gluroo::Result a, b = gluroo::Result::Ok;
    if (isDexcom(src)) {
        // Dexcom Share only has the last 24 hours, newest first: fetch back to the window's start, keep the window.
        const int64_t back = utcNow() - (end - window);
        if (back > (int64_t)dexcom::MAX_MINUTES * 60) {
            a = gluroo::Result::ServerError;
        } else {
            static ReadingBuffer* all = inPsram<ReadingBuffer>();  // ~10 KB: never on this task's stack
            if (!all) return;
            all->clear();
            {
                net::Guard g;
                a = dexcom::fetch(src.dexUser, src.dexPass, src.dexOutsideUs, (int)(back / 60) + 5, dexcom::MAX_COUNT,
                                  *all);
            }
            for (size_t i = 0; i < all->size(); i++)
                if ((*all)[i].epoch >= end - window && (*all)[i].epoch <= end) h.readings.add((*all)[i]);
            h.readings.dropReposts();
        }
    } else {
        net::Guard g;
        a = gluroo::fetchEntries(src, MAX_READINGS, h.readings, end - window, end + 1);
        h.readings.dropReposts();
        if (a == gluroo::Result::Ok && treatments)
            b = gluroo::fetchTreatments(src, end - window - LOOKBACK_SECONDS, h.treatments, h.basals, end + 1);
    }
    h.end = end;
    h.window = window;
    h.ok = a == gluroo::Result::Ok && b == gluroo::Result::Ok;
    Serial.printf("[glucose] history: %lld h ending %lld: %s, %u readings, %u treatments, %u basals\n",
                  (long long)(window / 3600), (long long)end, h.ok ? "ok" : "failed", (unsigned)h.readings.size(),
                  (unsigned)h.treatments.size(), (unsigned)h.basals.size());
    Lock l;
    *histShared = h;
    histVersion++;
}

void run(void*) {
    uint32_t next = 0;
    uint8_t fetchedHours = 0;
    TickType_t wait = 0;
    Config src;  // only the source and its link, token or login are read; copied when they change
    uint32_t srcSeen = 0;
    task = xTaskGetCurrentTaskHandle();
    background::workerReady(wake);
    for (;;) {
        // Asleep until the next fetch is due or something wakes it (settings saved, looking back, a wider
        // graph, the update check), not polling: nothing to do between fetches, and no work or memory churn.
        ulTaskNotifyTake(pdTRUE, wait);
        wait = portMAX_DELAY;
        background::runPending();  // the update check, whatever the glucose source (Background.h)
        bool treatments, restart, again;
        int64_t wantEnd, wantWindow;
        uint32_t wantId;
        {
            Lock l;
            wantEnd = histWantEnd;
            wantWindow = histWantWindow;
            wantId = histWantId;
            if (srcSeen != sourceVersion) {
                srcSeen = sourceVersion;
                src.source = source.source;
                src.url = source.url;
                src.token = source.token;
                src.dexUser = source.dexUser;
                src.dexPass = source.dexPass;
                src.dexOutsideUs = source.dexOutsideUs;
            }
            treatments = treatmentsOn;
            restart = dropData;
            again = retry;
            dropData = retry = false;
        }
        if (again) work->tokenRejected = false;
        if (restart) {
            // In place: a Data is ~18 KB, more than this task's stack, so never a temporary.
            work->readings.clear();
            work->treatments.clear();
            work->basals.clear();
            work->onBoardIob = work->onBoardCob = gluroo::NO_VALUE;
            work->onBoardMs = 0;
            work->haveTreatments = work->haveResult = work->tokenRejected = false;
            work->result = gluroo::Result::Ok;
            work->entriesWindow = 0;
            lastFullFetchMs = lastTreatmentsMs = 0;
            treatmentsWindow = 0;
            reloadAfterGap = false;
            work->source = src.source;
            dexcom::reset();
            publish(src.hasSource() ? "fetching" : "not set up");
            next = millis();
        }
        if (fetchNow.exchange(false)) next = millis();
        if (windowHours.load() > fetchedHours) next = millis();  // a wider graph needs more readings now
        if (!src.hasSource() || work->tokenRejected) continue;  // until the settings are saved
        // Not during a conversation: Grok's TLS session and audio come first. Caught up right after; WiFi,
        // the clock and the conversation don't wake this task, so it looks again every 2 seconds meanwhile.
        if (WiFi.status() != WL_CONNECTED || utcNow() < 1700000000 || grok::active()) {
            wait = pdMS_TO_TICKS(2000);
            continue;
        }
        if (wantEnd && wantId != histDoneId) {  // someone is looking at that window: it goes first
            histDoneId = wantId;
            fetchHistory(src, treatments, wantEnd, wantWindow);
            wait = 0;  // then on with the regular fetch
            continue;
        }
        const int32_t left = (int32_t)(next - millis());
        if (left > 0) {
            wait = pdMS_TO_TICKS(left);
            continue;
        }
        fetchedHours = windowHours.load();
        next = millis() + fetch(src, treatments);
        wait = 0;  // works out the wait until the next one
    }
}

}  // namespace

void begin() {
    lock = xSemaphoreCreateMutex();
    shared = inPsram<Data>();
    work = inPsram<Data>();
    histShared = inPsram<History>();
    histWork = inPsram<History>();
    if (!shared || !work || !histShared || !histWork) {
        Serial.println("[glucose] no PSRAM for the data: glucose off");
        return;
    }
    xTaskCreatePinnedToCore(run, "glucose", 16384, nullptr, 1, nullptr, 0);
}

void configure(const Config& c, bool sourceChanged) {
    if (!lock) return;
    Lock l;
    if (sourceChanged || c.source != source.source || c.url != source.url || c.token != source.token ||
        c.dexUser != source.dexUser || c.dexPass != source.dexPass || c.dexOutsideUs != source.dexOutsideUs)
        dropData = true;
    source.source = c.source;
    source.url = c.url;
    source.token = c.token;
    source.dexUser = c.dexUser;
    source.dexPass = c.dexPass;
    source.dexOutsideUs = c.dexOutsideUs;
    treatmentsOn = c.treatmentsOn();
    sourceVersion++;
    retry = true;
    fetchNow = true;
    wake();
}

void setWindowHours(uint8_t hours) {
    windowHours = hours;
    wake();
}

void fetchSoon() {
    fetchNow = true;
    wake();
}

bool configured() {
    if (!lock) return false;
    Lock l;
    return source.hasSource();
}

const char* describe(const Data& d) {
    return d.source == GlucoseSource::Dexcom ? dexcom::describe(d.result) : gluroo::describe(d.result);
}

bool take(Data& out, uint32_t& seen) {
    if (!lock || !shared) return false;
    Lock l;
    if (seen == version) return false;
    out = *shared;
    seen = version;
    return true;
}

void requestHistory(int64_t end, int64_t window) {
    if (!lock) return;
    Lock l;
    histWantEnd = end;
    histWantWindow = window;
    histWantId++;
    wake();
}

bool takeHistory(History& out, uint32_t& seen) {
    if (!lock || !histShared) return false;
    Lock l;
    if (seen == histVersion) return false;
    out = *histShared;
    seen = histVersion;
    return true;
}

String status() {
    if (!lock) return "off";
    Lock l;
    return lastStatus;
}

bool parseSchedule(const String& text, uint16_t* slots) {
    int startSlot[24];
    uint16_t rate[24];
    int n = 0;
    int pos = 0;
    while (pos < (int)text.length() && n < 24) {
        int comma = text.indexOf(',', pos);
        if (comma < 0) comma = text.length();
        const String part = text.substring(pos, comma);
        pos = comma + 1;
        const int eq = part.indexOf('='), colon = part.indexOf(':');
        if (eq < 0 || colon < 0 || colon > eq) continue;
        const int h = part.substring(0, colon).toInt(), m = part.substring(colon + 1, eq).toInt();
        const float r = part.substring(eq + 1).toFloat();
        if (h < 0 || h > 23 || m < 0 || m > 59 || r < 0 || r > 20) continue;
        startSlot[n] = (h * 60 + m) / 30;
        rate[n] = (uint16_t)lroundf(r * 100);
        n++;
    }
    if (n == 0) return false;
    for (int slot = 0; slot < 48; slot++) {
        int best = -1;  // the latest entry starting at or before this slot; before the first, the last one (wraps)
        for (int i = 0; i < n; i++)
            if (startSlot[i] <= slot && (best < 0 || startSlot[i] >= startSlot[best])) best = i;
        if (best < 0)
            for (int i = 0; i < n; i++)
                if (best < 0 || startSlot[i] > startSlot[best]) best = i;
        slots[slot] = rate[best];
    }
    return true;
}

}  // namespace glucose
