// "Hey Grok": the only reader of the board's microphone. While idle it listens for the wake word, entirely on the
// device; during a conversation it hands the audio to the Grok client (capture) instead. Nothing is recorded.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace wake {

bool begin();                // after audio::begin(); loads the model and starts the microphone task
void setEnabled(bool on);    // microphone on (not muted)
bool enabled();
void setDetect(bool on);     // the "Hey Grok" setting: run the detector while idle
bool heard();                // true once per detection
uint32_t lastHeardMs();      // millis() of the last detection, 0 = never
// How clearly the last detection was heard, for choosing between devices that heard the same "Hey Grok": the
// voice over this device's own background noise in tenths of a dB (independent of the microphone's gain), and
// the detector's average score (0-255).
int16_t heardSnr();
uint8_t heardConfidence();
uint8_t level();             // microphone loudness 0-255, for the animation

// Over music the microphone goes through the echo canceller (src/Echo.*) before the detector. What the detector
// hears then: 0 the plain microphone, 1 echo-cancelled (the default), 2 cancelled and suppressed.
void setOverMusic(uint8_t mode);
uint8_t getOverMusic();
// Since the last call, over the 10 ms frames the canceller ran: RMS of the microphone, the loopback reference,
// the cancelled and the suppressed signal; how many frames; the slowest frame in microseconds.
void stats(float rms[4], uint32_t& frames, uint32_t& maxUs);

// Conversation audio: mono 16 kHz. startCapture() drops anything older; while capturing, the detector pauses.
// Audio heard while Grok or a chime plays is left out (music is paused during a conversation).
void startCapture();
void stopCapture();
size_t available();
size_t takeCaptured(int16_t* mono, size_t max);

}  // namespace wake
