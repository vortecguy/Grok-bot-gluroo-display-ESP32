# Grok Bot Glucose

[Guide](docs/GUIDE.md) · [Warnings and limitations](docs/SAFETY.md) · [Flyer (PDF)](docs/flyer.pdf) · [Download firmware](../../releases/latest) · [Flash instructions](#flash-a-release)

One firmware for the Freenove **FNK0104N** (ESP32-S3, 3.5" 480x320 touch screen, ES8311 codec with microphone and
speaker) that joins two hobby projects: **Gluroo Display**, a glucose screen, and **Grok Bot**, a "Hey Grok" voice
assistant. The screen shows the glucose, carbs and insulin of the person you follow, read from Gluroo's Global
Connect link or from Dexcom Share. Say "Hey Grok" and it switches to Grok, xAI's realtime voice assistant, with the latest BG kept in a
corner; when the conversation ends it switches back.

<p>
<img src="docs/img/20_glucose_home.png" width="240" alt="The glucose screen with the microphone icon">
<img src="docs/img/22_badge_listening.png" width="240" alt="Grok listening, with the BG in a box on the left">
<img src="docs/img/21_grok_with_badge.png" width="240" alt="Grok answering, microphone green">
</p>

> **For educational purposes only.** Grok Bot Glucose is a personal hobby project shared so others can learn from
> it. It is not a product and is **not supported in any way**: no help, fixes, updates or warranty. Use it at your
> own risk. **It is not a medical device**: never make treatment decisions from it, it has no glucose alarms, and
> its data can be late, missing or wrong. Read [the warnings and limitations](docs/SAFETY.md). Not affiliated with
> or endorsed by Gluroo, Dexcom, xAI, X, Freenove, Google (YouTube) or Home Assistant.

Status: **0.3.6** (December 2026). Running every day on one FNK0104N with a real Gluroo link, and tested with a
made-up Nightscout server (`tools/glucose/fake_nightscout.py`). Dexcom Share is built and unit-tested but not yet
tried with a real Dexcom account.

## Glucose

| Feature | How |
|---|---|
| Glucose screen | Gluroo Display's screen, unchanged: latest BG in its range colour with trend, change and age, active carbs and IOB, basal, a 6/12/24 h graph with boluses, carbs and the carb and insulin curves, an optional forecast, the large-number view, and swiping back up to 30 days. Read from Gluroo's Nightscout URL and token (or another Nightscout site), or from **Dexcom Share** (glucose, trend and graph only: Dexcom has no boluses, carbs or IOB), every ~5 minutes in a background task (`src/GlucoseFeed.*`), with Gluroo Display's schedule and re-post filter. The settings page offers one card per source, and the chosen one's settings open under it. See the [guide](docs/GUIDE.md#the-glucose-screen). |
| Which screen | Glucose is home once a Gluroo link is set. Grok's screen comes up for a conversation, a ringing timer, an announcement or a drop-in call, and hands back 2 s after. Without a link the unit is a plain Grok Bot. |
| BG badge | On Grok's screen, the latest BG, trend and age in a box on the left, with the same stale stages as the main screen (orange age, crossed out, `---` after an hour). |
| Microphone icon | Left of the clock on the glucose screen: gray = "Hey Grok" armed, green = heard, red with a slash = muted. Tap it to talk to Grok. |
| Tap the clock | Reads the BG, trend, age and IOB out loud from recorded clips (`src/Voice.*`, ADPCM in `src/voice/voice.bin`), through Grok's audio queue. Played on the device, with no cloud text-to-speech: the number is never sent anywhere to be spoken, and it works offline. Double tap shows the settings address. |
| Asking Grok | Offered only with a link set (`src/GlucoseTools.*`). By default (**Let Grok see a glucose summary** = No) Grok gets only `say_glucose` and no glucose information, so nothing from Gluroo or Dexcom reaches xAI. Set to Yes, it also gets `glucose`, which gives Grok current or stale, the range against your targets, the trend, minutes old, IOB and carbs in the last 3 h, **and deliberately no number**. `say_glucose` plays the clip read-out, and Grok's short reply follows it. Grok is told never to say or guess a glucose value and to give no dosing advice. The number stays on the device for two reasons: a language model can garble numbers, and it is personal health information with no need to reach a cloud AI. |
| Memory and network | Glucose fetches pause during a conversation and catch up after. Background HTTPS (glucose, calendar, the key check) takes turns (`src/NetLock.h`), and TLS buffers live in PSRAM. |
| Settings | One page in sections: Grok; Clock, screen and sound; Glucose (with the forecast warning); Home; Intercom; YouTube Music. A unit that ran Gluroo Display keeps its glucose settings. |

## Grok


| Feature | How |
|---|---|
| WiFi | WiFiManager. First boot opens hotspot `GrokBot-xxxxxx`; the screen shows a QR code that joins it. Hold the screen 6 s to reopen it. |
| Sign in | Once online without a key, the screen shows a QR code for the device's settings page (`http://<ip>/param`, also `grokbot-<name>.local`). Paste an xAI API key from console.x.ai; the device checks it with `GET /v1/api-key` and shows the sign-in screen again if xAI rejects it. |
| Agent + name | The Chief of Staff character (orange rounded hexagon, two pill eyes), animated per state; the agent name shows under it while listening, thinking or talking. Captions of Grok's reply below, revealed in step with the speech (setting). |
| Microphone icon | Top left. Gray = idle (wake word armed), green = in a conversation (from the wake word until it hangs up), red with a slash = muted. Tap it to mute/unmute; persisted. |
| Tap the agent | Starts listening without the wake word. While Grok talks, a tap stops it and listens. Hold 1 s to hang up. |
| Discussion mode | After each answer it keeps listening for `followUpSec` (default 16 s) for a follow-up, then hangs up with a tone. "Stop", "thank you", "that's all" and the like end it at once (matched on the device, and Grok can also call `end_conversation`). |
| Timers | "Set a 5 minute timer for eggs". Shown top right. When one finishes: beeps, then Grok says "Your eggs timer is done", then two rounds of beeps with the mic open, and again, for up to 5 minutes. "Stop" or "thank you", a tap, or "Hey Grok" (when no conversation is open) silences it. Kept in RAM. |
| Reminders | "Remind me at 3 pm tomorrow to call the plumber" / "in 20 minutes". Kept in NVS; Grok announces them when due. |
| Calendar | The Google Calendar "secret address in iCal format", pasted on the settings page. Read every 10 minutes (`src/Ics.*`, `src/Calendar.*`); Grok announces meetings `lead` minutes before (default 5) and answers "what's on my calendar". |
| Smart home | **Home Assistant:** URL + long-lived token on the settings page. Grok passes your request as a short command to HA's conversation API (Assist), which controls any device exposed to Assist; Smart Life devices come in through HA's Tuya integration (`src/Home.*`). |
| YouTube Music | "Play my liked songs", "play Hello by Adele", "play some Taylor Swift", "next song", "pause the music". Plays from a YouTube Music account through the bridge from the [grokbot_speaker](https://github.com/vortecguy/Grok-bot-speaker-ESP32) project (`bridge/`), which runs on a home server; each device's token picks the account. Music pauses while Grok talks, during alarms, drop-ins, announcements and the BG read-out, and carries on afterwards; chimes play over it. Hold the screen 1.5 s to pause it. "Hey Grok" is heard over it: the codec loops back what the speaker plays, and an echo canceller takes the music out of the microphone (`src/Echo.*`). Set the bridge address and this device's token on the settings page. |
| Web search | xAI's `web_search` and `x_search` tools, on by default. |
| Location | "Your town" on the settings page (e.g. Dallas, Texas) is given to Grok in every conversation, for weather and local questions. |
| Memory | Each conversation with xAI starts from nothing, so the device keeps what should carry over (`src/Memory.*`, LittleFS on the `spiffs` partition). **Facts:** "remember that my dog is called Biscuit", or anything lasting you mention; Grok saves a short note with its `remember` tool and is given the notes at the start of every conversation (up to 40). "What do you remember about me?", "forget that". **The last conversation:** its transcript is kept, and read by Grok only when you ask to continue it. "Erase what Grok remembers" on the settings page deletes both. |
| Network name | Each unit answers to `grokbot-<name>.local`, the device name made DNS-safe (Kitchen: `grokbot-kitchen.local`), or `grokbot-<the hotspot's six characters>.local` before it has a name; the router's device list shows the same. It also takes `grokbot.local` when no other device answers to it. Grok tells you the address when asked how to change its settings. |
| Drop-in | "Drop in on Kitchen": a two-way call to another Grok Bot in the home, connected at once (the other side chimes and shows who it is). Works like a speakerphone: speech is sent while someone talks, and each device's mic pauses while its speaker plays. Tap to hang up. Each device can refuse drop-ins (setting). |
| Announcements | "Make an announcement": after a tone it records your voice until you stop (or tap), then every other Grok Bot plays a chime, "Announcement from Office" in Grok's voice, and your recording. |
| Several units in earshot | When two or more Grok Bots with the same house code hear one "Hey Grok", the one that heard you best answers and the others stay quiet. Each compares your voice against its own background noise, so a louder microphone doesn't win by itself. It takes about 0.3 s, and only when other units are online. A unit whose timer is ringing always takes it, to stop the alarm. Units on firmware from before this feature still answer as before. |

## Layout

| Path | What |
|---|---|
| `src/main.cpp` | Start-up, WiFi, settings page and its guard, sign-in, touch, which screen shows, screen pacing |
| `src/GlucoseFeed.*` | Glucose fetch task: Gluroo Display's schedule, history for looking back, a copy published to the loop |
| `src/GlucoseView.*`, `src/Render.*` | The glucose screen (Gluroo Display's renderer), its taps and swipes, and the BG badge |
| `src/Gluroo.cpp`, `src/NightscoutParse.h`, `src/Glucose.h`, `src/Basal.h`, `src/Treatments.h` | Nightscout client and parsing, ranges and stale rules, the carb, insulin and forecast models |
| `src/Dexcom.*`, `src/DexcomParse.h`, `include/DexcomCAs.h` | Dexcom Share client (from GlucoCube): login, session, readings; GTS roots for Dexcom's servers |
| `src/WebGuard.h` | Who may use the pages: this device's own name or address only, no requests from other web pages, the wait after a wrong settings password |
| `src/Voice.*`, `src/Speech.h`, `src/VoiceClips.h`, `src/Adpcm.h` | The spoken BG: sentence building, clip index, ADPCM decoding into Grok's audio queue |
| `src/GlucoseTools.*` | Grok's `glucose` and `say_glucose` tools |
| `src/NetLock.h` | One background HTTPS request at a time |
| `src/Grok.*` | Realtime client: `wss://api.x.ai/v1/realtime?model=grok-voice-latest`, 16 kHz PCM both ways, server VAD, discussion-mode timers |
| `src/Wake.*` | The only microphone reader: "Hey Grok" detector when idle (over music, on the echo-cancelled signal), capture buffer during a conversation (dropped while Grok or a chime plays) |
| `src/Audio.*` | ES8311 codec: mic in (left) with the DAC's own output looped back (right), streamed speech out (1-minute PSRAM ring), chimes, and a 4-second music queue that plays only while no speech is queued. The bus runs at 32 kHz for music; speech is interpolated up and the microphone decimated down, so the rest of the device works at 16 kHz |
| `src/Firmware.*`, `include/FirmwareHtml.h` | Updates over WiFi: the `/firmware` page, the trial and going back, automatic updates from the release feed |
| `src/Music.*` | YouTube Music: the bridge calls behind Grok's music tools, and the streaming of raw PCM from the bridge into the music queue |
| `src/Echo.*` | SpeexDSP echo canceller (PSRAM, 20 ms filter), run only while music plays |
| `src/Ui.*` | All drawing. **The agent's look is in the "Look" block and `drawAgent()`** |
| `src/Panel.*`, `src/Touch.*` | Display (with a region push for animation) and touch |
| `src/Config.*` | Settings in NVS |
| `src/Assistant.*` | Grok's function tools (timers, reminders, calendar, Home Assistant, end conversation), the alarm, announcements |
| `src/Memory.*` | Saved facts and the last conversation's transcript (LittleFS), and the remember / forget / recall tools |
| `src/Ics.*`, `src/Calendar.*` | iCalendar reader (RRULE, EXDATE, overrides; tested by `test/host/ics_test.cpp`) and the fetch task |
| `src/Home.*` | Home Assistant conversation API client |
| `src/Intercom.*` | Drop-in and announcements on the local network: UDP discovery and calls, TCP announcements, AES-128-GCM with a key from the house code |
| `tools/intercom/peer.py` | A computer as another Grok Bot, for testing drop-in and announcements with one board |
| `src/Ws.*` | Our WebSocket client (replaces IDF 4.4's, which overflowed on xAI's long Cloudflare headers) |
| `include/RootCAs.h` | GTS Root R1/R4 + GlobalSign Root CA (api.x.ai's and Google Calendar's chain) |
| `include/LetsEncryptCAs.h` | ISRG Root X1/X2, for Home Assistant over https |
| `include/NightscoutCAs.h` | Amazon Root CA 1, Starfield G2, ISRG X1/X2, for Gluroo and Nightscout sites |
| `tools/glucose/fake_nightscout.py` | A made-up Nightscout server for testing without real data |
| `tools/voice/` | Rebuilds the voice clips |
| `lib/` | TFLite Micro, ESP-NN, micro frontend (wake word), SpeexDSP 1.2.1 (echo cancelling), Nayuki qrcodegen (MIT); see `lib/README.md` |
| `tools/wake/` | Wake word training (`gen_grok.sh` + the shared microWakeWord pipeline) |
| `test/host/` | `make -C test/host preview` renders Grok's screens, `combined` the mic states and badges, `glucose` the glucose screen, `speech` the spoken sentences, `sources` tests the Dexcom and Nightscout parsing and the page guard |

## Secrets

None are in this repository or the firmware. The xAI key, WiFi, Gluroo URL and token, Dexcom login,
calendar address, Home Assistant token, house code, music token and settings password are entered on the device's settings
page and kept in its NVS flash (the settings password only as a salted hash). A saved token or password is only ever sent
to the address or account it was entered for: changing the Gluroo, Home Assistant or music address, or the Dexcom
username, forgets it.

## Flash a release

Download the files from [Releases](../../releases/latest). Each release has `GrokBot-Glucose-<version>-full.bin` (bootloader, partitions and app, flashed at 0x0) and
`-app.bin` (the app alone, for 0x10000, which keeps saved settings). The full image erases the saved WiFi and keys:

```sh
esptool.py --chip esp32s3 write_flash 0x0 GrokBot-Glucose-v0.3.6-full.bin
```

## Updates over WiFi

Once it runs this firmware, there's no need for USB again. **Update firmware** in the settings page's menu opens
`/firmware`. It shows the version, offers a newer release with a **Download and install** button, and takes an
`-app.bin` picked by hand. It also has **Automatic updates** (off until you turn them on). With them on, the display
checks once after it starts and once a day at the hour set (3 AM by default), and installs a newer release when
nothing is going on: no conversation, music, call or alarm. To have the most memory free for the download, it
restarts first and installs early in the next start-up.

Every update is checked before the display restarts into it. It has to be an ESP32-S3 app image that carries
this firmware's ID text, and a download has to match the size and SHA-256 that were published with it. A new version
starts on trial. If it crashes, or isn't online with the glucose fetched within 10 minutes, the display goes back to
the previous version by itself. An automatic update that went back isn't tried again; the next release is.
Settings are kept throughout.

The releases are read from the project site, `https://vortecguy.github.io/Grok-bot-gluroo-display-ESP32/firmware/latest.json`,
which the release workflow publishes with GitHub Pages (`src/Firmware.*`, `include/FirmwareHtml.h`).

## Making a release

Set `GROKBOT_VERSION` in `platformio.ini`, write the notes in `docs/releases/v<version>.md`, commit, then push a
tag: `git tag v0.3.6 && git push origin v0.3.6`. GitHub Actions (`.github/workflows/firmware.yml`) builds the
files with `tools/make-release.sh`, publishes the release, then deploys the update feed (`firmware/latest.json` and
the app file) to GitHub Pages, where the displays find it. The repository's Pages source must be **GitHub Actions**,
and the `github-pages` environment must allow `v*` tags to deploy. The same script works locally:
`PIO="$HOME/.local/bin/uvx --from platformio pio" tools/make-release.sh v0.3.6` writes them to `release/`.
Every push to `main` is also built, so a commit that doesn't compile shows a red cross on GitHub.

## Build and flash

PlatformIO isn't installed globally; run it through uv:

```sh
~/.local/bin/uvx --from platformio pio run -e fnk0104n                 # build
~/.local/bin/uvx --from platformio pio run -e fnk0104n -t upload       # flash (board on USB-C)
~/.local/bin/uvx --from platformio pio device monitor                  # serial log
```

## Drop-in and announcements

Give every Grok Bot a name and the same house code on its settings page. Devices find each other on the local
network by UDP broadcast (port 47820) and talk directly; nothing goes through xAI. Every packet is encrypted and
authenticated with AES-128-GCM under a key made from the house code, so other devices on the network can't join,
listen or send announcements. The protocol is described at the top of `src/Intercom.cpp`.

**One answer to "Hey Grok".** A unit that hears the wake word broadcasts a claim (`WAKE` packet): how far your voice
stood above its background noise, in dB, over the loudest 0.4 s of the last 1.2 s. It waits 0.3 s for claims
from the others. The strongest answers, with ties going to the detector's score and then the device id, and it
says so, so a unit that heard it late stays quiet too. Units without the feature ignore the packet type.

Testing with one board: run a computer as a second device with `tools/intercom/peer.py` (see its README); its
`contend` command makes the computer claim each "Hey Grok" at a chosen strength.

## Found on the hardware

- **Busy waits starve core 0.** `HTTPClient::writeToStream` waits for data in `Stream::timedRead`, which never
  sleeps. With music and the echo canceller on core 0, the 3.5 MB calendar arrived slowly enough that the calendar
  task spun for seconds, the idle task never ran and the task watchdog reset the board. Downloads now read what
  has arrived and sleep 5 ms otherwise (`src/Calendar.cpp`, as `gluroo::readBody`). The microphone task stays on
  core 0: on core 1, Grok's TLS handshake held it up for 1.5 s and the start of the request would be lost.

- **Partial screen updates must be whole panel rows.** The ST77922 garbles a window narrower than the panel,
  so `panel::pushRegion` sends the landscape column band 116..363 as full-width portrait rows.
- **Audio deltas are large** (~80 KB of base64, about 2 s of speech each). They are decoded straight out of the
  message (`handleAudioDelta` in `src/Grok.cpp`); everything else goes through ArduinoJson with a PSRAM
  allocator. Parsing them as JSON in internal RAM failed and dropped seconds of speech.
- **xAI sends an answer several times faster than it is spoken**, each piece of transcript just before its
  audio. Captions are tied to the audio stream position and revealed as it plays.
- **TLS memory.** Two TLS connections at once (Grok's WebSocket and another HTTPS request) ran internal RAM out
  and left Grok unable to connect. mbedTLS now allocates its buffers in PSRAM (`tlsCalloc` in `src/main.cpp`).
- **Speed:** `src/Ui.cpp` and `src/Panel.cpp` build with `-O2` (pragma); drawing the character went from
  30 ms to 10 ms. A frame takes about 19 ms to draw and 13 ms to send while active (`[bench]` and `[ui]` log
  lines). The panel transfer, not the CPU, now limits the frame rate.
- **Wake word:** detections scored 137-255 against a cutoff of 133; near misses reached 127.
- **Glucose task stack.** Building an 18 KB `glucose::Data` on the feed task's 16 KB stack boot-looped the board;
  it is now cleared in place, and the task uses about 3 KB. After a fetch over HTTP, about 75 KB of internal RAM
  is free with a 61 KB largest block; over HTTPS to Gluroo, about 73 KB with a 53 KB largest block.
- **Parsing JSON straight from a TLS stream failed** on Gluroo's 40 KB answers ("unexpected answer from Gluroo",
  ArduinoJson `IncompleteInput`), and waiting longer made the stream's busy loop trip the idle task's watchdog.
  `gluroo::readBody` now reads the whole answer into PSRAM, sleeping 5 ms when nothing is waiting, then parses.

- **Echo cancelling over music, measured.** Register 0x44 = 0x58 puts the DAC's output on the right channel of
  the ADC's serial data (Espressif's "ADCL + DACR"), a reference in step with the microphone. SpeexDSP's canceller
  needs about 50 KB: in internal RAM it left about 22 KB and TLS to xAI and Gluroo failed ("esp-aes: Failed to
  allocate memory"), so it lives in PSRAM. There a 1024- or 512-tap filter took 10-29 ms per 10 ms frame, the
  microphone task never waited and the watchdog reset the board; 320 taps with the suppressor off takes 5-9 ms and
  keeps up. A budget turns it off for 5 s if it ever takes over 60 % of a second. With music at the volume tested,
  the microphone heard it at RMS 100-650; after about 40 s of adapting, 10-18 dB of it was removed on the louder
  passages, down to about the room's own noise (RMS 40-60).

## Still open

- **Echo.** The echo canceller runs only over music. The microphone is still not sent while Grok answers, so you
  can't interrupt Grok by voice; tap instead. Cancelling during Grok's speech too would need the canceller's time
  on the same core as the TLS connection's, which hasn't been tried.
- **Calendar time zones.** An event's TZID is taken to be the device's own time zone; events created in another
  zone (with a TZID rather than UTC) would be off by the difference.
- **Development hooks** on the serial port: `t` starts a conversation, `p<text>` starts one with <text> as the
  first message (tests the tools without speaking). Glucose: `g` shows the last fetch, `u<url>` reads from another
  Nightscout URL until restart (such as `fake_nightscout.py`), `w` swipes back on the graph, `f` sends the frame
  buffer for a screenshot. Echo cancelling: `m` logs the microphone, loopback, cancelled and suppressed levels
  once a second for 10 s, `e0`/`e1`/`e2` has the wake word hear the plain microphone, the cancelled signal (the
  default) or the cancelled and suppressed one over music, `r` dumps the codec's registers. Intercom: `h<code>` sets a house code until restart,
  `d<name>` drops in, `a` records an announcement, `x` hangs up.
- **Drop-in speech detection** uses a fixed level (raw RMS 200, or 3x the noise floor). Quiet speakers across a
  room may need it lower; room noise above it keeps the other side's microphone paused.

## Rebuilding the wake word model

On a Linux machine with an NVIDIA GPU, after `tools/wake/setup.sh` and `get_data.py` in `/opt/wake-train`:

```sh
mkdir -p /opt/wake-train/grok && ln -s /opt/wake-train/data /opt/wake-train/grok/data
bash tools/wake/gen_grok.sh
python train_wake.py --root /opt/wake-train/grok
cp /opt/wake-train/grok/trained/wakeword/tflite_stream_state_internal_quant/stream_state_internal_quant.tflite src/voice/hey_grok.tflite
```

The wake word training data has mixed licences, so the model is for non-commercial personal use.

## Licences

The code that came from Gluroo Display is MIT licensed ([LICENSE](LICENSE)). Libraries, fonts, certificates and
platform components are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), with full texts in
[LICENSES](LICENSES); thanks are in [CREDITS.md](CREDITS.md). Two parts are for **non-commercial use only**: the
voice clips in `src/voice/voice.bin` (made with OmniVoice, whose model is CC BY-NC 4.0) and the "Hey Grok" model
(trained on data with mixed licences, some non-commercial). The big digits use Logisoso (SIL Open Font License 1.1).
