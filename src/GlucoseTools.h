// Grok's glucose tools. glucose: what Grok may know (the range against the user's targets, trend, age, staleness,
// insulin on board, carbs logged), never the BG number itself, so it can't misstate it. say_glucose: the device
// reads the numbers out from the recorded clips (src/Voice.*). Offered only when a Gluroo link is set.
#pragma once

#include <Arduino.h>

namespace glucosetools {

void begin();
String functionsJson();  // "" when there is no Gluroo link; otherwise starts with a comma
String instructions();   // the lines added to Grok's instructions
bool call(const String& name, const String& args, String& result);  // false: not one of these

}  // namespace glucosetools
