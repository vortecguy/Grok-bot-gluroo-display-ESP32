// The FNK0104N's ES8311 codec: microphone in, and streamed speech out through the speaker amplifier.
// Speech, chimes and the microphone are 16 kHz, 16-bit, which is also the rate Grok is asked to send and receive.
// The I2S bus runs at 32 kHz so music can carry up to 16 kHz: speech is interpolated up and the microphone
// decimated down by two (a 33-tap half-band filter each way), so nothing outside this module sees the bus rate.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace audio {

constexpr uint32_t RATE = 16000;      // speech, chimes, the microphone
constexpr uint32_t BUS_RATE = 32000;  // the I2S bus, and music
constexpr uint32_t MUSIC_RATE = BUS_RATE;

enum class Chime : uint8_t { Listen, Done, Error, Alarm, Attention };  // Alarm: one round of beeps

bool begin();                     // after touch::begin() (shares its I2C bus)
void setVolume(uint8_t percent);  // 0 = silent
void setMic(bool on);             // powers the ADC path up (0 dB) or mutes it
// Microphone: stereo 16-bit frames at 16 kHz. Left (MIC_SLOT) is the microphone; right (REF_SLOT) is what the DAC
// played, looped back inside the codec: the echo canceller's reference. Returns the frames read.
constexpr int MIC_SLOT = 0, REF_SLOT = 1;
size_t readMic(int16_t* stereo, size_t frames, uint32_t waitMs);

// Streamed playback (mono, 16 kHz). Queues up to a minute; returns the samples accepted.
size_t play(const int16_t* mono, size_t samples);
void stop();              // drop everything queued, at once (barge-in)
bool playing();           // queued audio or the speaker still on
bool speaking();          // queued audio, or real sound sent to the speaker in the last 200 ms (amp may be idling)
// Stream positions, in samples since start-up: what has been queued, and what has gone to the speaker.
uint32_t queuedPos();
uint32_t playedPos();
uint32_t lastSoundMs();   // millis() when the speaker last played real audio (not music)
uint32_t lastMusicMs();   // millis() when the speaker last played music
uint8_t reg(uint8_t r);   // a codec register, for the serial dump
uint8_t level();          // current output loudness 0-255, for the animation
void chime(Chime c);

// Music (mono, MUSIC_RATE): a second queue that plays only while the one above is empty, so speech and chimes
// play over it and the music carries on afterwards. playing(), speaking() and lastSoundMs() don't count it, so
// the rest of the device (the wake word, the BG read-out) behaves as before.
constexpr uint32_t MUSIC_QUEUE = MUSIC_RATE * 4;  // samples
size_t playMusic(const int16_t* mono, size_t samples);  // returns the samples accepted
size_t musicSpace();
void stopMusic();           // drop the queued music, at once
void setMusicGain(uint8_t percent);  // 100 = as streamed; lower ducks it (under a conversation)
void holdMusic(bool hold);  // true: queued music waits, so the stream backs up instead of playing
uint32_t musicPlayedPos();  // music samples that have gone to the speaker since start-up

}  // namespace audio
