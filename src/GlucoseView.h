// The glucose screen (gluroo-display's): builds what Render draws from the feed's data and the settings, and
// handles its taps and swipes. The main loop decides when it is on screen.
//
// Touch, as in gluroo-display: tap the BG value for the large number (any tap goes back), COB or IOB to hide/show
// that curve, the graph for 6/12/24 hours. Swipe right on the graph for the window before, left to come back, or
// tap NOW; it returns to now by itself after a while (a setting). Tap the clock to hear the BG (double tap: the
// settings address). Tap the microphone to ask Grok.
#pragma once

#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

#include "GlucoseFeed.h"
#include "Render.h"

namespace gview {

// What a tap asks the rest of the device to do.
enum class Action : uint8_t { None, AskGrok, SpeakBg };

void begin();

// Refreshes the state from the latest data; call every loop pass. mic: the icon left of the clock. infoUrl and
// infoHost: the settings address shown after a double tap on the clock.
void update(const glucose::Data& d, const uint16_t* schedSlots, Mic mic, const String& infoUrl, const String& infoHost);
bool needsDraw();  // something on the glucose screen changed since the last draw()
void draw(GFXcanvas16& g, U8G2_FOR_ADAFRUIT_GFX& u8);
void invalidate();  // draw again (it was covered by another screen)

Action tap(int16_t x, int16_t y);
void swipe(bool right, int16_t y);
Action poll();  // a single tap on the clock once no second tap followed

const ScreenState& state();  // for the BG badge on Grok's screen
bool showingGlucose();       // the glucose view itself, not a message such as "Loading Gluroo data"

}  // namespace gview
