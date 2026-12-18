# Grok Bot Glucose (working title)

Grok Bot (the "Hey Grok" assistant) and Gluroo Display (glucose screen) in one firmware, on the Freenove FNK0104N.
Started as a copy of grokbot_display (github.com/vortecguy/Grok-bot-ESP32); the glucose side comes from
gluroo-display (github.com/vortecguy/gluroo-display). Read BRIEF.md first: what comes from where, how the two share
the screen, audio and memory, and the order of work. The code here is still the display version until that work is done.

- Keep the intercom protocol (src/Intercom.*, version 1, port 47820) compatible with the display and speaker units.
- Secrets (xAI key, WiFi, Gluroo link and token, Home Assistant token, calendar, house code) are entered on the device's settings page
  only: never in code, logs or commits.
- Spoken glucose numbers come from the data through the recorded clips (Speech.h), never from Grok's own words.
- Keep gluroo-display's stale-data rules: old readings are never shown or spoken as new.
- Docs keep the "for educational purposes only, not supported in any way" wording, and gluroo-display's
  "not a medical device" and "not affiliated with Gluroo" warnings.
- Build with: ~/.local/bin/uvx --from platformio pio run
