// Wake word detection with a microWakeWord streaming model (tools/wake) on TensorFlow Lite Micro.
// Audio: 16 kHz from the ES8311 ADC -> the TFLite micro frontend (40 mel channels, 30 ms window, 10 ms step; the
// same settings microWakeWord trains with) -> int8 features -> the model, 3 feature frames per inference.
// (This version also owns the microphone and feeds the conversation capture buffer.)
#include "Wake.h"

#include <Arduino.h>
#include <math.h>

#include <atomic>

#include <tensorflow/lite/micro/micro_allocator.h>
#include <tensorflow/lite/micro/micro_interpreter.h>
#include <tensorflow/lite/micro/micro_mutable_op_resolver.h>
#include <tensorflow/lite/micro/micro_resource_variable.h>
#include <tensorflow/lite/experimental/microfrontend/lib/frontend.h>
#include <tensorflow/lite/experimental/microfrontend/lib/frontend_util.h>

#include "Audio.h"
#include "Echo.h"

extern const uint8_t wake_model_start[] asm("_binary_src_voice_hey_grok_tflite_start");

namespace wake {
namespace {

constexpr int FEATURES = 40;          // mel channels
constexpr int STRIDE = 3;             // feature frames per inference (the model's input)
constexpr int STEP_SAMPLES = 160;     // 10 ms
constexpr size_t ARENA = 32 * 1024;     // the model uses about 21 KB
constexpr size_t VAR_ARENA = 2 * 1024;
constexpr int WINDOW = 5;             // inferences averaged before deciding
// 133 (0.52): "Hey Grok" detections scored 137-255 and near misses up to 127 in testing. Watch the serial log's "[wake] close" lines while testing.
constexpr uint8_t CUTOFF = 133;
constexpr uint32_t QUIET_AFTER_MS = 2000;   // after a detection
constexpr uint32_t ECHO_TAIL_MS = 350;      // the speaker's own sound, still in the room after it stops
constexpr int WARMUP = 100;           // inferences ignored after a reset while the model's state fills
constexpr uint32_t CAPTURE = audio::RATE * 10;  // 10 s: covers the WebSocket connect after the wake word

FrontendState frontend;
tflite::MicroInterpreter* interp = nullptr;
tflite::MicroResourceVariables* vars = nullptr;
TfLiteTensor* input = nullptr;
TfLiteTensor* output = nullptr;
float inScale = 1;
int inZero = 0;

volatile bool on = false;
volatile bool detect = true;
volatile bool capturing = false;
// Over music the detector hears the microphone with the music taken out (echo::process); the serial "e" command
// switches what it hears, for comparing: 0 the plain microphone, 1 echo-cancelled, 2 cancelled and suppressed.
volatile uint8_t overMusic = 1;
constexpr uint32_t ECHO_RUN_MS = 1000;  // the canceller runs while music plays and this long after
constexpr uint32_t ECHO_BUDGET_US = 600000;  // of each second
constexpr uint32_t ECHO_REST_MS = 5000;
// Since the last stats(), over the frames the canceller ran: sums of squares of the microphone, the loopback, the
// cancelled and the suppressed signal, the number of frames, and the slowest frame.
volatile double statSq[4] = {0, 0, 0, 0};
volatile uint32_t statFrames = 0, statMaxUs = 0;
volatile bool flag = false;
volatile uint32_t heardMs = 0;
volatile int16_t heardSnrDb10 = 0;
volatile uint8_t heardConf = 0;

// The voice's strength at a detection: the loudest LOUD_FRAMES of the last LEVEL_FRAMES 10 ms steps (about where
// "Hey Grok" was said) against the background noise, followed as a slowly rising minimum.
constexpr int LEVEL_FRAMES = 120, LOUD_FRAMES = 40;
float levels[LEVEL_FRAMES];  // mean squares, listening task only
int levelHead = 0, levelCount = 0;
float noiseSq = 0;

void trackLevel(float meanSq) {
    levels[levelHead] = meanSq;
    levelHead = (levelHead + 1) % LEVEL_FRAMES;
    if (levelCount < LEVEL_FRAMES) levelCount++;
    if (noiseSq <= 0 || meanSq < noiseSq) noiseSq = meanSq < 1 ? 1 : meanSq;
    else noiseSq *= 1.0004f;  // rises 2x in about 17 s of steady sound, so speech barely lifts it
}

int16_t voiceSnr() {
    if (levelCount == 0 || noiseSq <= 0) return 0;
    float top[LOUD_FRAMES];
    int n = 0;
    for (int i = 0; i < levelCount; i++) {  // keep the LOUD_FRAMES largest
        const float v = levels[i];
        if (n < LOUD_FRAMES) { top[n++] = v; continue; }
        int lo = 0;
        for (int k = 1; k < n; k++) if (top[k] < top[lo]) lo = k;
        if (v > top[lo]) top[lo] = v;
    }
    float sum = 0;
    for (int i = 0; i < n; i++) sum += top[i];
    const float db = 10.f * log10f((sum / n) / noiseSq);
    return (int16_t)lroundf(fmaxf(-100.f, fminf(1000.f, db * 10.f)));
}
volatile uint8_t micLevel = 0;

int16_t* cap = nullptr;
std::atomic<uint32_t> capHead{0};  // written by the microphone task
std::atomic<uint32_t> capTail{0};  // moved by the reader (the Grok client)

void resetState() {
    FrontendReset(&frontend);
    if (vars) vars->ResetAll();
}

int8_t quantise(uint16_t v) {
    // Training divides the frontend's output by 25.6 (pymicro-features); the model's input tensor has its own
    // int8 scale and zero point.
    const float real = v / 25.6f;
    int q = (int)lroundf(real / inScale) + inZero;
    return (int8_t)(q < -128 ? -128 : q > 127 ? 127 : q);
}

void pushCapture(const int16_t* mono, int n) {
    const uint32_t h = capHead.load(), t = capTail.load();
    if (CAPTURE - (h - t) < (uint32_t)n) return;  // full: the reader has stalled; drop
    for (int i = 0; i < n; i++) cap[(h + i) % CAPTURE] = mono[i];
    capHead.store(h + n);
}

void listen(void*) {
    static int16_t stereo[STEP_SAMPLES * 2];
    static int16_t mono[STEP_SAMPLES];
    static int16_t raw[STEP_SAMPLES];
    static int16_t ref[STEP_SAMPLES];
    static int16_t suppressed[STEP_SAMPLES];
    static_assert(STEP_SAMPLES == echo::FRAME, "the echo canceller works on the wake word's 10 ms steps");
    uint8_t recent[WINDOW] = {0};
    int frames = 0, inferences = 0, slot = 0;
    uint32_t quietUntil = 0;
    bool needReset = true;
    float smooth = 0;
    for (;;) {
        if (!on) {
            needReset = true;
            micLevel = 0;
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        const size_t got = audio::readMic(stereo, STEP_SAMPLES, 100);
        if (got != STEP_SAMPLES) continue;
        for (int i = 0; i < STEP_SAMPLES; i++) {
            raw[i] = stereo[2 * i + audio::MIC_SLOT];
            ref[i] = stereo[2 * i + audio::REF_SLOT];
        }
        // Music: take it out of the microphone, with what the DAC played as the reference. Only while music plays
        // and a second after (it costs a few ms a frame); speech and chimes pause the detector instead (below).
        // A budget: if the canceller takes more than ECHO_BUDGET of a second, it would fall behind the microphone,
        // the reads would never wait, and this task would starve the others on its core (the watchdog resets the
        // board). It then stays off for ECHO_REST_MS and the detector hears the plain microphone, as without it.
        static uint32_t windowStart = 0, windowUs = 0, restUntil = 0;
        if (millis() - windowStart >= 1000) {
            if (windowUs > ECHO_BUDGET_US) {
                restUntil = millis() + ECHO_REST_MS;
                Serial.printf("[echo] %u ms of the last second: too slow, off for %u s\n", (unsigned)(windowUs / 1000),
                              (unsigned)(ECHO_REST_MS / 1000));
            }
            windowStart = millis();
            windowUs = 0;
        }
        const bool music = millis() - audio::lastMusicMs() < ECHO_RUN_MS && (int32_t)(millis() - restUntil) >= 0;
        if (music) {
            echo::process(raw, ref, mono, overMusic == 2 ? suppressed : nullptr);
            windowUs += echo::lastUs();
            if (overMusic != 2) memcpy(suppressed, mono, sizeof suppressed);  // the log then shows it as cancelled
            double sq[4] = {0, 0, 0, 0};
            for (int i = 0; i < STEP_SAMPLES; i++) {
                sq[0] += (double)raw[i] * raw[i];
                sq[1] += (double)ref[i] * ref[i];
                sq[2] += (double)mono[i] * mono[i];
                sq[3] += (double)suppressed[i] * suppressed[i];
            }
            for (int k = 0; k < 4; k++) statSq[k] = statSq[k] + sq[k];
            statFrames = statFrames + 1;
            if (echo::lastUs() > statMaxUs) statMaxUs = echo::lastUs();
            if (overMusic == 0) memcpy(mono, raw, sizeof mono);
            else if (overMusic == 2) memcpy(mono, suppressed, sizeof mono);
        } else {
            memcpy(mono, raw, sizeof mono);
        }
        float sum = 0;
        for (int i = 0; i < STEP_SAMPLES; i++) sum += (float)mono[i] * mono[i];
        const float rms = sqrtf(sum / STEP_SAMPLES);
        const float lvl = rms < 60 ? 0 : fminf(255.f, (log10f(rms) - 1.8f) * 110.f);
        smooth = lvl > smooth ? lvl : smooth * 0.8f + lvl * 0.2f;
        micLevel = (uint8_t)smooth;

        // Not while the speaker plays: queued audio, or real sound within the echo tail (the amplifier idling
        // on silence afterwards doesn't count, so a follow-up question is heard ~0.35 s after Grok stops).
        const bool echo = audio::queuedPos() != audio::playedPos() || millis() - audio::lastSoundMs() < ECHO_TAIL_MS;
        if (capturing) {
            if (!echo) pushCapture(mono, STEP_SAMPLES);
            needReset = true;
            continue;
        }
        if (!detect || !interp || echo) {
            needReset = true;
            continue;
        }
        if (needReset) {
            resetState();
            frames = inferences = 0;
            memset(recent, 0, sizeof recent);
            levelCount = 0;
            needReset = false;
        }
        trackLevel(sum / STEP_SAMPLES);
        size_t used = 0;
        const FrontendOutput out = FrontendProcessSamples(&frontend, mono, STEP_SAMPLES, &used);
        if (out.size != FEATURES) continue;
        int8_t* dst = input->data.int8 + frames * FEATURES;
        for (int i = 0; i < FEATURES; i++) dst[i] = quantise(out.values[i]);
        if (++frames < STRIDE) continue;
        frames = 0;
        if (interp->Invoke() != kTfLiteOk) continue;
        recent[slot] = output->data.uint8[0];
        slot = (slot + 1) % WINDOW;
        if (++inferences < WARMUP || (int32_t)(millis() - quietUntil) < 0) continue;
        int total = 0;
        for (uint8_t p : recent) total += p;
        static uint32_t lastNearMs = 0;
        if (total / WINDOW >= 80 && total / WINDOW < CUTOFF && millis() - lastNearMs > 1000) {
            lastNearMs = millis();
            Serial.printf("[wake] close (average %d of %d needed)\n", total / WINDOW, CUTOFF);
        }
        if (total / WINDOW >= CUTOFF) {
            heardSnrDb10 = voiceSnr();
            heardConf = (uint8_t)(total / WINDOW);
            heardMs = millis();
            flag = true;
            quietUntil = millis() + QUIET_AFTER_MS;
            memset(recent, 0, sizeof recent);
            Serial.printf("[wake] heard (average %d, voice %.1f dB over the noise)\n", total / WINDOW, heardSnrDb10 / 10.f);
        }
    }
}

bool loadModel() {
    FrontendConfig cfg;
    cfg.window.size_ms = 30;
    cfg.window.step_size_ms = 10;
    cfg.filterbank.num_channels = FEATURES;
    cfg.filterbank.lower_band_limit = 125.0f;
    cfg.filterbank.upper_band_limit = 7500.0f;
    cfg.noise_reduction.smoothing_bits = 10;
    cfg.noise_reduction.even_smoothing = 0.025f;
    cfg.noise_reduction.odd_smoothing = 0.06f;
    cfg.noise_reduction.min_signal_remaining = 0.05f;
    cfg.pcan_gain_control.enable_pcan = 1;
    cfg.pcan_gain_control.strength = 0.95f;
    cfg.pcan_gain_control.offset = 80.0f;
    cfg.pcan_gain_control.gain_bits = 21;
    cfg.log_scale.enable_log = 1;
    cfg.log_scale.scale_shift = 6;
    if (!FrontendPopulateState(&cfg, &frontend, 16000)) return false;

    const tflite::Model* model = tflite::GetModel(wake_model_start);
    if (model->version() != TFLITE_SCHEMA_VERSION) return false;
    static tflite::MicroMutableOpResolver<20> ops;
    ops.AddCallOnce();
    ops.AddVarHandle();
    ops.AddReadVariable();
    ops.AddAssignVariable();
    ops.AddReshape();
    ops.AddStridedSlice();
    ops.AddConcatenation();
    ops.AddConv2D();
    ops.AddDepthwiseConv2D();
    ops.AddMul();
    ops.AddAdd();
    ops.AddMean();
    ops.AddFullyConnected();
    ops.AddLogistic();
    ops.AddQuantize();
    ops.AddAveragePool2D();
    ops.AddMaxPool2D();
    ops.AddPad();
    ops.AddPack();
    ops.AddSplitV();
    // Internal RAM keeps inference fast; the arenas are small.
    uint8_t* arena = (uint8_t*)heap_caps_malloc(ARENA, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint8_t* varArena = (uint8_t*)heap_caps_malloc(VAR_ARENA, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!arena || !varArena) return false;
    tflite::MicroAllocator* varAlloc = tflite::MicroAllocator::Create(varArena, VAR_ARENA);
    vars = tflite::MicroResourceVariables::Create(varAlloc, 20);
    static tflite::MicroInterpreter interpreter(model, ops, arena, ARENA, vars);
    if (interpreter.AllocateTensors() != kTfLiteOk) return false;
    input = interpreter.input(0);
    output = interpreter.output(0);
    if (input->type != kTfLiteInt8 || input->bytes != STRIDE * FEATURES || output->type != kTfLiteUInt8) return false;
    inScale = input->params.scale;
    inZero = input->params.zero_point;
    interp = &interpreter;
    Serial.printf("[wake] model ok, arena %u bytes used\n", (unsigned)interp->arena_used_bytes());
    return true;
}

}  // namespace

bool begin() {
    cap = (int16_t*)ps_malloc(CAPTURE * sizeof(int16_t));
    if (!cap) return false;
    if (!echo::begin()) Serial.println("[echo] no memory for the echo canceller");
    const bool model = loadModel();  // without it the microphone still works for tap-to-talk
    // Core 0. Not core 1: there Grok's TLS handshake after "Hey Grok" held this task up for 1.5 s, which loses the
    // start of the request (the capture buffer only fills if this task keeps reading).
    xTaskCreatePinnedToCore(listen, "mic", 8192, nullptr, 3, nullptr, 0);
    return model;
}

void setEnabled(bool v) { on = v; }
bool enabled() { return on; }
void setDetect(bool v) { detect = v; }

bool heard() {
    if (!flag) return false;
    flag = false;
    return true;
}

uint32_t lastHeardMs() { return heardMs; }
int16_t heardSnr() { return heardSnrDb10; }
uint8_t heardConfidence() { return heardConf; }
uint8_t level() { return micLevel; }

void setOverMusic(uint8_t mode) { overMusic = mode > 2 ? 1 : mode; }
uint8_t getOverMusic() { return overMusic; }

void stats(float rms[4], uint32_t& frames, uint32_t& maxUs) {
    const uint32_t n = statFrames;
    for (int k = 0; k < 4; k++) {
        rms[k] = n ? sqrtf((float)(statSq[k] / ((double)n * STEP_SAMPLES))) : 0;
        statSq[k] = 0;
    }
    frames = n;
    maxUs = statMaxUs;
    statFrames = statMaxUs = 0;
}

void startCapture() {
    capTail.store(capHead.load());
    capturing = true;
    flag = false;
}

void stopCapture() { capturing = false; }

size_t available() { return capHead.load() - capTail.load(); }

size_t takeCaptured(int16_t* mono, size_t max) {
    const uint32_t h = capHead.load(), t = capTail.load();
    size_t n = h - t;
    if (n > max) n = max;
    for (size_t i = 0; i < n; i++) mono[i] = cap[(t + i) % CAPTURE];
    capTail.store(t + n);
    return n;
}

}  // namespace wake
