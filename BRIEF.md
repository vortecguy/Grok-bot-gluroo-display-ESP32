# Grok Bot Glucose: project brief

One Freenove FNK0104N that is both a Grok Bot (the "Hey Grok" voice assistant with timers, reminders, calendar,
smart home, drop-in and announcements) and a Gluroo Display (latest BG, active carbs, insulin on board, basal, the
graph and the forecast). The glucose screen is what the unit shows when idle. Grok takes over the screen only
while a conversation, timer, announcement or drop-in is on. It stays compatible with the other Grok Bots: same
intercom protocol, so this unit, the display units and the speakers can drop in on and announce to each other.

## Starting point

- **Base:** `grokbot_display` at commit `3b0fa1f`, plus `70f961f` (announce a message in Grok's voice) and the
  speaker's `271dd58` (TFLM reference kernels, which the old `reference/` ignore rule had kept out of git).
- **Glucose side:** `gluroo-display` at commit `7b0f7c9` (forecast hidden while pump data is behind, basal
  durations). The untracked `hey_grok.tflite` and `tools/wake/gen_grok.sh` there are leftovers from training Grok's
  wake word; grokbot_display has the same files.

Same board, same platform (espressif32 6.11.0), same libraries, same 480x320 landscape drawing.
`Touch.*` is identical in both projects. Grok's `Panel.*` is gluroo-display's plus partial redraws (`pushRegion`).

## 1. Files from gluroo-display

Bring across unchanged:

| File | What |
|---|---|
| `src/Gluroo.*`, `src/NightscoutParse.h` | Fetch readings, treatments and on-board figures from the Global Connect link |
| `src/Glucose.h`, `src/Basal.h`, `src/Treatments.h` | Data types, IOB/COB and basal models, the forecast |
| `src/Render.*` | The glucose screen. Takes a `ScreenState` and draws a whole frame |
| `src/Speech.h`, `src/VoiceClips.h`, `src/Adpcm.h`, `src/voice/voice.bin` | Spoken BG from recorded clips |
| `tools/voice/` | Rebuilds `voice.bin` |
| `test/host/speech.cpp` | Speech sentence test |
| `LICENSES/Logisoso-OFL-1.1.txt` | The glucose digits' font |
| `docs/SAFETY.md` | Warnings and limitations, kept close to word for word |

Not needed: `Panel.*`, `Touch.*` (Grok's are the same or newer), `Wake.*` and `hey_gluroo.tflite` (one wake word
only, below), and gluroo-display's `Audio.*`. Its clip player gets ported onto Grok's audio driver (section 3).

## 2. The screen

| State | Screen |
|---|---|
| Idle | The glucose screen (Render), with Grok's mic icon in place of gluroo-display's |
| "Hey Grok" heard, or tap the mic icon | Grok's conversation screen (Ui) until the conversation ends, then back to glucose |
| "Hey Grok" heard, but another unit heard it better | Nothing: the glucose screen stays (`intercom::wakeClaim()` is Lost) |
| Timer ringing, announcement, drop-in, meeting alert | Grok's screen while it lasts |
| Not signed in to xAI | Glucose screen still works; a small notice where the mic icon goes |
| No Gluroo link set | Grok's idle screen, as now |
| Settings / setup / QR | Grok's existing screens |

When Grok hands the screen back:

- **Conversation:** when the follow-up window (`followUpSec`, 16 s by default) closes with nothing heard, plus
  about 2 s so the screen doesn't switch the instant Grok stops talking.
- **Hang-up or tap:** at once.
- **Timer, announcement, drop-in, meeting alert:** when it is stopped, finished or hung up.
- **Error or lost connection:** at once, after the error is spoken.
- If several overlap (a timer rings during a conversation), stay on Grok until the last one ends.

### The BG badge on Grok's screen

So the glucose never disappears entirely, Grok's screen shows a small badge in the left column under the mic
icon (about x 0-112, y 104-200, outside the animated band `ANIM_X..ANIM_X+ANIM_W`):

- The value in its range colour (Render's colours and limits), the trend arrow, and the age ("4 min").
- The same stale rules as the glucose screen: orange age at 10 min, value crossed out and "NO NEW BG" at
  `staleMinutes`, value hidden at 60 min. No badge at all when no Gluroo link is set.
- Drawn from the same data and helpers as Render (one function used by both, not a second copy of the rules), and
  included in `ui::staticHash` so it is pushed only when it changes: a new reading, the age ticking over a minute,
  or a stale step.
- Tapping it returns to the glucose screen, as a tap on any empty part of Grok's screen does.

Touch:

- All of gluroo-display's taps stay as they are: graph window, AC/IOB toggles, looking back through history.
- **Tap the clock:** speaks BG, trend, age and IOB from the clips, as in gluroo-display.
- **Tap the mic icon:** opens Grok, as tapping the agent does now.
- A tap on Grok's screen that isn't a control goes back to glucose and ends the conversation.

Redraw costs: Render draws a full frame, while Ui does partial updates for the animation. Make sure switching
between them forces a full push, and that the glucose screen only redraws when its data, the clock or the age changes.

## 3. Audio and the wake word

- **One wake word: "Hey Grok".** Two detectors at once would double internal RAM (about 100 KB arena) and CPU.
- **Clips on Grok's driver.** Grok's `Audio` (`play`, `stop`, `chime`, positions) is the more capable one. Decode the
  ADPCM clips into PCM and feed them through `audio::play`. Remove `audio::say` from gluroo-display's code.
- **Grok and glucose numbers.** Grok's `glucose` tool gives it the range against the targets, the trend, the
  age, IOB and carbs logged, but never the BG number, so it can't misstate one. When the user asks for the
  number itself ("what's my BG", "what's my sugar"), Grok calls `say_glucose`, which plays the clip sentence.
  If the data is stale, the tool says so and gives no range, which matches what the screen does.
- **Barge-in and timers:** Grok's existing rules apply to clip playback too (a tap or "Hey Grok" stops it).

## 4. Network and memory

The internal RAM limit matters more than flash (the two builds come to about 2.6 + 1.6 MB, and the app partition
is about 6.5 MB).

- Each TLS session needs about 40 KB. Grok's firmware already puts those buffers in PSRAM (`tlsCalloc` in
  main.cpp), so the cost to internal RAM is small; still, the Grok WebSocket, Gluroo fetches, calendar and Home Assistant
  should not all have TLS open at once. **Pause Gluroo polling while a Grok conversation is open**, and
  catch up as soon as it ends. The screen keeps showing the age, so a missed poll is visible.
- Gluroo fetches run in their own task (`src/GlucoseFeed.*`, like the calendar's), and `src/NetLock.h` makes the
  calendar, the glucose fetch and the xAI key check take turns, so only one background HTTPS request is in flight.
- Keep the large buffers (history, treatments, speech ring, recordings) in PSRAM, as both projects do.
- Log free internal heap and the largest free block on the settings page and serial. Test the worst case: drop-in
  while a meeting alert fires during a Gluroo fetch.

## 5. Settings

Merge the two `Config` structs into one, stored under one NVS namespace:

- **From Grok:** key, name, voice, persona, location, timezone, 24 h, volume, brightness, follow-up, mute,
  wake word, chimes, captions, web search, flip, calendar, Home Assistant, device name, house code, drop-in.
- **From gluroo-display:** Global Connect URL and token, units, limits, night brightness and hours, treatments,
  IOB/carb times, ISF, carb ratio, curve shapes, basal schedule, future strip, forecast, stale minutes, graph view
  state.
- **Shared settings, which become one each:** timezone, 24 h, volume, brightness, flip. gluroo-display's
  `microphone` becomes Grok's `wakeWord` / `muted`.
- Group the settings page into sections: Grok, Glucose, Home, Intercom.

## 6. Order of work

1. **Done.** Open work committed in both source repos and brought across; the gluroo-display files from section 1
   added and compiling next to Grok's; settings structs merged (glucose keys in the `grokbot` namespace, read once
   from the old `gluroo` namespace on a unit that ran gluroo-display). Gluroo certificates in
   `include/NightscoutCAs.h`; `make -C test/host speech` renders the spoken answers.
2. **Done.** One settings page in sections: Grok; Clock, screen and sound (volume, day and night brightness,
   time zone, 24 h, flip); Glucose (with the forecast warning box); Home (calendar, Home Assistant);
   Intercom. The Gluroo token follows Grok's secret rules: never shown, blank keeps it, `-` removes it. Saving sets
   hands them to the glucose feed (`applyGlucose`); step 4 applies night brightness.
3. **Done, not yet run on hardware.** `glucose::` feed task with gluroo-display's schedule, skipped while
   `grok::active()` and caught up after. It publishes a copy that the loop takes (`glucose::take` into `glu`), so
   drawing never races the fetch. Each fetch logs its result, free internal RAM, the largest block and the task's
   unused stack (16 KB now; trim once measured); serial `g` shows the last one. Still to check on the board: heap
   during a conversation that starts mid-fetch, and a full day of polling.
4. **Done, previewed on the Mac, not yet run on hardware.** `src/GlucoseView.*` builds the glucose screen from
   the feed's data and handles its taps and swipes. main.cpp picks the screen (`glucoseOnScreen()`): glucose when
   it is home, Grok's while `grokBusy()` (a conversation or its error, a call, an announcement, an alarm, a
   notice) and `HAND_BACK_MS` (2 s) after. Tapping the mic on the glucose screen asks Grok, or shows the sign-in
   screen for a minute if not signed in. A tap on an empty part of Grok's screen (the badge too) ends the
   conversation and goes back. Looking back is fetched by the feed task (`glucose::requestHistory`). Night
   brightness applies everywhere; Grok's screen never goes below 20 % at night. `make -C test/host combined`
   renders the mic states and the badge cases. Clock tap: logged only until step 5.
5. **Done, not yet heard on hardware.** `src/Voice.*` decodes the clips into Grok's audio queue (`audio::play`,
   80 ms lead-in for the amplifier, gluroo-display's word and sentence gaps). Tapping the clock speaks; tapping it
   again while it speaks stops it; asking Grok or a conversation starting stops it too. `voice::facts()` and
   `voice::sayGlucose()` are what step 6's tools call. Check on the board: clip loudness next to Grok's voice at
   the same volume setting.
6. **Done, not yet tried with Grok.** `src/GlucoseTools.*`: `glucose` returns current or stale, the range
   against the targets, trend, age, IOB and carbs logged in the last 3 hours, and deliberately no BG number;
   `say_glucose` queues the clip read-out ahead of Grok's reply. Grok's instructions say never to say or guess a
   glucose value and to give no dosing advice. Both are offered only with a Gluroo link set.
7. **Partly done, on the board (Freenove FNK0104N), with `tools/glucose/fake_nightscout.py` standing in for
   the Gluroo link** (serial `u<url>` points the feed at it until restart; `g` shows the last fetch; `w` swipes
   back on the graph; `f` dumps the frame for a screenshot). Seen working: the glucose screen as home, history
   when swiping back, the mic icon starting Grok, Grok's screen with the BG badge, hand-back 2 s after the
   conversation, "how is my sugar doing?" answered from the `glucose` tool with no number spoken, and
   `say_glucose` playing 12 clips with Grok's short reply queued after. Fixed on the way: the feed task
   overflowed its stack by building an 18 KB `Data` on it (now cleared in place; 12.8 KB of 16 KB unused over
   HTTP), the `glucose` tool said "none" before the first fetch (now "loading"), and the boot logged an NVS
   error looking for the old settings (now asked quietly). Internal RAM after a fetch: about 75 KB free, largest
   block 61 KB. On the real Gluroo link over HTTPS: "unexpected answer from Gluroo" until answers were read into
   PSRAM before parsing (`gluroo::readBody`); then 137 readings, about 73 KB internal RAM free, largest block
   53 KB, 11 KB of the task's stack unused. Still to do: a full day of polling with stale and missed-poll handling, clip loudness next to Grok's voice, and
   wake arbitration with a display unit and a speaker in the same room.
8. **Done.** README (glucose section first, then Grok's features), `docs/GUIDE.md` (install, the two screens,
   touch, asking Grok about glucose, the glucose screen, old data, forecast warning, settings, troubleshooting),
   `docs/SAFETY.md` (Gluroo Display's warnings plus Grok's: never given the number, a number Grok says is not from
   the data, no dosing advice, what goes to xAI), `docs/flyer.html` and `flyer.pdf` (Chrome headless,
   `--print-to-pdf`), `THIRD_PARTY_NOTICES.md`, `CREDITS.md`, `LICENSE` (Gluroo Display's MIT). The display
   project's flyer and project page are removed from this repo. Screenshots are from the board with made-up data.

9. **Done.** The direct Smart Life (Tuya cloud) connection is removed: Tuya's cloud API allows only 10 devices.
   Smart home control is Home Assistant only, through Grok's `home_assistant` tool (Assist), with no screen of its
   own. Saving the settings erases any Tuya keys a unit still has.
10. **Done, on the board.** YouTube Music from grokbot_speaker (`src/Music.*`, the 32 kHz bus, the music queue,
    the settings, Grok's `play_music`, `music_control` and `now_playing`), this unit on the bridge with its own
    account. "Hey Grok" over music: the ES8311 loops its DAC output back on the ADC's right channel (register 0x44)
    and SpeexDSP's echo canceller (`src/Echo.*`, PSRAM, 320 taps) takes the music out of the microphone before
    the detector; measured 10-18 dB removed once adapted, 5-9 ms per 10 ms frame. Still to check: "Hey Grok"
    detections and false triggers over loud music, plain microphone against cancelled (serial `e0`/`e1`).

11. **Done, on the board.** Updates over WiFi, as in GlucoCube, the speaker and the pixel clock (`src/Firmware.*`):
    the `/firmware` page, automatic updates from the Pages feed (check, restart, install early in the next
    start-up), a trial with rollback, and the release workflow deploying the feed. The "signed in" check moved into
    a task: it waited behind the calendar's download, which froze the screen for ~35 s after every start.

## Open questions

- Product name and repo name (this folder is `grokbot_gluroo`).
- Whether the glucose screen should show Grok's next timer or meeting in a corner.
- Whether Grok should speak low/high alerts on its own. gluroo-display deliberately has no alarms; adding them
  changes the safety position and needs its own decision.
