// Spoken BG from the recorded clips (src/voice/voice.bin), through Grok's audio driver. The numbers come straight
// from the data, by the screen's rules (src/Speech.h): old readings are never spoken as new. Grok never reads a
// glucose number out in its own voice; its tool plays this instead.
#pragma once

#include <Arduino.h>

#include "GlucoseFeed.h"
#include "Speech.h"

namespace voice {

bool begin();  // checks the clips are in flash
// The latest BG, its trend and age, and IOB, as one sentence. False if nothing was queued (no clips, volume 0, or
// the speaker is busy with something else). what: a short log line of what was said. inConversation: Grok's tool
// is asking, so it is queued even though the speaker is on (Grok's reply plays after it).
bool sayGlucose(const glucose::Data& d, String* what = nullptr, bool inConversation = false);
bool speaking();  // the read-out is still playing
void stop();

// The facts the read-out is made from, for Grok's glucose tool too.
speech::Facts facts(const glucose::Data& d);

}  // namespace voice
