# Grok Bot Glucose guide

Grok Bot Glucose is one firmware for the Freenove FNK0104N touch screen that does two jobs. Most of the time it
shows the glucose, carbs and insulin of the person you follow, read from Gluroo about every 5 minutes. When you say
**"Hey Grok"**, the screen switches to Grok, xAI's voice assistant, and switches back when the conversation is over.

> **For educational purposes only. Not supported in any way. Not a medical device.** Everything on this screen can
> be late, missing or wrong, it has no alarms, and Grok is an AI that can be wrong. Read
> [the warnings and limitations](SAFETY.md) first. Not affiliated with or endorsed by Gluroo, xAI or Freenove.

<p>
<img src="img/20_glucose_home.png" width="400" alt="The glucose screen: 164 rising after a meal, COB and IOB, the clock, a gray microphone, and a 6-hour graph with two meals, their boluses and the forecast">
<img src="img/22_badge_listening.png" width="400" alt="Grok's screen while listening, with the BG 142 rising in a box on the left">
</p>

- [Install](#install)
- [The two screens](#the-two-screens)
- [Touch controls](#touch-controls)
- [Talking to Grok about glucose](#talking-to-grok-about-glucose)
- [Hearing the BG](#hearing-the-bg)
- [The glucose screen](#the-glucose-screen)
- [How it shows old data](#how-it-shows-old-data)
- [Looking back](#looking-back)
- [The graph's curves, the estimate and the forecast](#the-graphs-curves-the-estimate-and-the-forecast)
- [Everything else Grok does](#everything-else-grok-does)
- [Settings](#settings)
- [Troubleshooting](#troubleshooting)

## Install

About 30 minutes, with a computer for the first step only.

### What you need

| | |
|---|---|
| **Display** | Freenove **FNK0104N**: ESP32-S3 with a 3.5" 480×320 touch screen, 16 MB flash, 8 MB PSRAM, microphone and speaker amplifier. Other FNK0104 variants have different screens and will not work. |
| **Speaker** | A small 8 Ω, 1–3 W speaker with a 2-pin plug for the **SPEAKER** socket. Grok can't be heard without it. |
| **Cable and power** | A USB-C cable that carries data (some charging cables don't), then any USB power supply. |
| **WiFi** | A 2.4 GHz network. 5 GHz-only networks and networks with a sign-in page don't work. |
| **xAI API key** | From [console.x.ai](https://console.x.ai), with credit on the account. Conversations are billed by xAI. |
| **Glucose** | One of: **Gluroo**, set up for the person you follow, with **Global Connect** turned on: the Nightscout URL (`https://xxxxxxxx.ns.gluroo.com`) and access token from Gluroo → Settings → Global Connect → Nightscout. Another Nightscout site works the same way. Or **Dexcom Share**: the Dexcom username and password of the person wearing the sensor (the login in their Dexcom G6/G7 app, not a Follow account), with Share turned on in their app. Dexcom gives glucose, trend and graph only: no boluses, carbs, IOB or forecast. |
| **Smart home** (optional) | [Home Assistant](https://www.home-assistant.io) on your network, with the devices you want Grok to control exposed to its voice assistant (Assist). Smart Life lights and plugs come in through Home Assistant's Tuya integration. |
| **Music** (optional) | The YouTube Music bridge from the [Grok Bot speaker project](https://github.com/vortecguy/Grok-bot-speaker-ESP32) running on a computer or server at home, and a YouTube Music account. |

Keep the key, URL, tokens and passwords private: they are entered on the device's settings page only.

### 1. Flash the firmware

Each release has `GrokBot-Glucose-<version>-full.bin` (bootloader, partitions and app, written at `0x0`) and
`-app.bin` (the app alone, written at `0x10000`, which keeps the saved settings).

- **In a browser:** plug the board in, open <https://espressif.github.io/esptool-js/> in Chrome or Edge, set 921600
  baud, **Connect**, choose the board's port (`cu.usbmodem…` on a Mac, `COM…` on Windows), enter `0x0` and the
  `-full.bin` file, and **Program**. Unplug and replug when it finishes.
- **Command line:** `pip install esptool`, then
  `esptool.py --chip esp32s3 write_flash 0x0 GrokBot-Glucose-<version>-full.bin`.
- **From source:** see [Build and flash](../README.md#build-and-flash) in the README.

If the computer can't connect: try another cable or port, close anything else using the port, or hold **BOOT**,
press and release **RESET**, release **BOOT**, and connect again.

A unit that ran Gluroo Display keeps its glucose settings: they are read once from the old settings on first boot.
The `-full.bin` image erases all settings, so use `-app.bin` to keep them.

### 2. Join WiFi

On first boot the screen shows a QR code for its setup hotspot, `GrokBot-` and six characters. Scan it (or join that
network with the password shown), choose your home network on the page that opens, and save.

### 3. Sign in to Grok and add the Gluroo link

Once online, the screen shows a second QR code: the device's settings page. Scan it, or open the address shown
(`http://<ip>/param`; `http://grokbot-<name>.local` works on most networks) from a phone or computer on the same
WiFi.

1. Under **Grok**, paste the xAI API key. The device checks it with xAI and tells you if it is rejected.
2. Under **Clock, screen and sound**, set the time zone and your town.
3. Under **Glucose**, pick the source: **Gluroo** or **Dexcom Share** (or **Off**). Its settings open under it.
   For Gluroo, paste the URL and access token; for Dexcom, the username and password, and whether the account is
   outside the US. Check the targets. With Gluroo, enter the correction factor, carb ratio and basal schedule only
   if you want the estimate, the insulin curve and the forecast, and use your own values.
4. Optional, under **Home**: the Home Assistant address (as you open it in a browser, e.g.
   `http://homeassistant.local:8123`) and a long-lived access token. Make the token in Home Assistant: your
   profile → **Security** → **Long-lived access tokens** → **Create token**. Then, in Home Assistant, open
   **Settings → Voice assistants → Expose** and expose the lights, plugs and other devices Grok may control.
5. Optional, under **YouTube Music**: the bridge's address (e.g. `http://192.168.1.20:30480`) and this device's
   music token. Whoever runs the bridge makes a token for each device; the token picks which YouTube Music account
   it plays from.
6. Under **Settings password**, set one (8 or more characters). Without it, anyone on your WiFi can open the
   settings and upload firmware. The browser then asks for it, with the user name `admin`.
7. **Save.**

Within a minute the glucose screen appears. With the glucose source **Off** the device is a plain Grok Bot, with
Grok's screen as home.

### 4. Place it

- Where it can be seen, but not where it is your only way of knowing: it has **no alarm**.
- Within a few metres of where people talk, with the hole marked **MIC** uncovered.
- Within good WiFi range. To use it the other way up, set **Turn the picture upside down** to 1.

To move it to another network, hold a finger still on the screen for **6 seconds**: the setup hotspot opens again.
All other settings are kept.

## The two screens

| Screen | When |
|---|---|
| **Glucose** (home) | Whenever Grok has nothing to do. Gluroo's data with the clock and a microphone icon left of it. |
| **Grok** | From "Hey Grok" (or a tap on the microphone) until 2 seconds after the conversation ends. Also for a ringing timer, a reminder or meeting being announced, a drop-in call or an announcement from another Grok Bot. The latest BG stays on the left, in a small box. |

The small BG on Grok's screen shows the value in its range colour, the trend arrow and the age. It turns gray and
crossed out when stale, and shows `---` after an hour, like the main screen. It is hidden when there is no data.

The microphone icon is gray while "Hey Grok" is armed, green from the moment it hears you until the conversation
ends (your voice is being sent to xAI), and red with a slash when muted.

<img src="img/21_grok_with_badge.png" width="400" alt="Grok's screen while it talks, with a green microphone and the BG 140 steady, 2 min">

## Touch controls

**On the glucose screen**

| Touch | Does |
|---|---|
| **Tap the microphone** | Talk to Grok without saying "Hey Grok". If Grok isn't signed in yet, shows the sign-in QR code for a minute. |
| **Tap the clock** | Reads out the BG, trend, age and insulin on board in the recorded voice. Tap again to stop it. |
| **Double tap the clock** | Shows the settings address under the clock for a minute. |
| **Tap the BG value** | The large-number view. Tap anywhere to come back. |
| **Tap COB or IOB** | Hides or shows the carb or insulin curve. |
| **Tap the graph** | Graph length: 6 h → 12 h → 24 h. |
| **Swipe right / left on the graph** | Earlier hours / forward again. Tap **NOW** to return. |

**On Grok's screen**

| Touch | Does |
|---|---|
| **Tap Grok** | Starts listening without the wake word. While Grok talks, a tap stops it and listens. |
| **Hold Grok for 1 second** | Hangs up. |
| **Tap the microphone** | Mutes or unmutes "Hey Grok". Remembered after a power cut. |
| **Tap anywhere else** (the BG box too) | Ends the conversation and goes back to the glucose screen. |
| **Any tap while a timer rings** | Silences it. |

**While music plays:** hold a finger still on the screen for 1.5 seconds to pause it. "Hey Grok, resume the music"
picks it up again where it stopped.

**Anywhere:** hold still for 6 seconds to open the WiFi setup hotspot. If the screen is dimmed to off at night,
the first touch only lights it for 15 seconds.

## Talking to Grok about glucose

| You say | What happens |
|---|---|
| "Hey Grok, how's my sugar doing?" | As set: the device plays its recorded read-out (the default). With **Let Grok see a glucose summary** on, Grok answers from a summary the device gives it: current or old, in, above or below range, the trend, how many minutes old, insulin on board and carbs logged in the last 3 hours. **No number.** For example: "You're in range and steady, with about one and a half units on board." |
| "Hey Grok, what's my BG?" / "what's my number?" | Grok asks the device to read it out. You hear the recorded voice ("Blood sugar one hundred and forty, steady. Two minutes ago…"), then Grok adds a word or two. |
| "Should I take insulin?" | Grok won't advise on doses or treatment, and points you to your CGM app or care team. |

Grok is never given the glucose number, on purpose: a language model can garble a number while sounding sure of
it, and the number is personal health information that stays on the device instead of going to a cloud AI. Only
the device's recorded voice reads the number, straight from the data. **If Grok itself says a number, it
did not come from the data**: it may have heard someone say it in the room. Check the screen.

**All glucose data stays off xAI by default.** With **Let Grok see a glucose summary** set to **No** (the default),
Grok is given no glucose information at all: whatever you ask about your glucose ("how am I doing?", "what's my
number?"), Grok only asks the device to play its recorded read-out, which is put together and played on the
device. The number, trend and insulin stay local. Anything said aloud during a conversation still goes to xAI, as
with any speech. Set it to **Yes** to let Grok answer in its own words from the summary above (range, trend, age,
insulin and carbs, never the number); that summary then goes to xAI when you ask.

With no glucose source, Grok isn't offered these tools at all.

## Hearing the BG

Tapping the clock, or asking Grok for your number, reads out the latest data in a calm British voice made of
recorded clips stored in the firmware. The sentence is put together and played on the device itself: no cloud
text-to-speech, so the number isn't sent anywhere to be spoken, and it works without internet.

> "Blood sugar one hundred and fifty-eight, rising slowly. Three minutes ago. Four point one units of insulin on
> board."

It follows the same rules as the screen, so old data never sounds current:

| When | It says |
|---|---|
| The reading is newer than the stale limit | The value, its trend and its age. |
| Older than the stale limit (default 15 min) | "No new reading for 40 minutes. The last blood sugar was 158." |
| Older than an hour | "No new reading for over an hour." The value isn't read out, just as it isn't shown. |
| Gluroo can't be reached and the reading is stale | Adds "I can't reach Gluroo right now." |
| Gluroo's IOB is more than 10 minutes old | "The insulin figure is out of date." |

**Speaker volume** on the settings page sets both Grok's voice and the read-out. Tapping the clock again, tapping
the microphone or saying "Hey Grok" stops it.

## The glucose screen

<img src="img/glucose/screen-tour.png" alt="The glucose screen with numbered labels">

| # | Part | What it shows |
|---|---|---|
| 1 | **Latest BG and trend arrow** | The latest reading in its range colour: **green** in your target range, **orange** above it, **red** below it. Two arrows mean a fast change. `LOW` or `HIGH` means the sensor reported a value outside its range. |
| 2 | **COB \| IOB** | **COB**, carbs on board: grams still being absorbed, from the device's own carb model. **IOB**, insulin on board: Gluroo's own figure. Gray when the data behind them is old. |
| 3 | **Clock** | Local time from the internet. Tap to hear the BG. |
| 4 | **Microphone** | Gray: "Hey Grok" armed. Green: Grok heard you. Red with a slash: muted. Tap it to talk to Grok. |
| 5 | **Estimated BG** | Where BG may be, and when ("by 5:20p"). With the forecast on, where the forecast line ends 2 hours ahead. Hidden when the correction factor is not set or the data is old. When the pump data is more than 20 minutes behind, "Pump data 45 min old" (for example) shows here instead. |
| 6 | **Change and age** | The change since the previous reading and how long ago the latest reading was taken. The age turns orange after 10 minutes. |
| 7 | **Basal** (graph) | The basal rate the pump delivered (solid) and your scheduled basal (dashed, if entered). |
| 8 | **Readings** | One dot per reading, coloured like the value. Gaps mean no readings arrived; nothing is filled in. |
| 9 | **Carb and insulin scale** | Grams of carbs per hour (g/h), for the curves at the bottom. It grows so a big meal is never cut off. |
| 10 | **Current basal rate** | The latest rate the pump reported, with its age in gray when it is more than 15 minutes old. |
| 11 | **Now** | The dotted line is the present. To its right, the next 2 hours. |
| 12 | **BG scale and target range** | Fixed scale from 40 to 400 mg/dL. The dark green band is your target range. |
| 13 | **Next 2 hours** | The carb and insulin curves carried forward, stippled and dashed because they are projections. |
| 14 | **Forecast BG line** | Dotted, because it is an estimate and not a reading. See [the forecast](#the-forecast). |
| 15 | **Graph length** | 6h, 12h or 24h. |
| 16 | **Carbs absorbing and insulin acting** | Pink fill: how fast carbs are being absorbed. Blue line: how fast insulin is acting, in the same units. **Hot pink** fills the gap where carbs are ahead of insulin, when BG tends to rise. |
| 17 | **Carbs and boluses** | A pink dot with its grams for each carb entry; a blue bar with its units for each bolus. |

The picture above is from Gluroo Display, which has the same glucose screen. A small **orange dot** in the top right
corner means the last fetch failed; what you see is from earlier.

**Large-number view.** Tap the BG to show just the reading, very large, with its trend, change, IOB and COB. Tap
anywhere to return.

<img src="img/glucose/large.png" width="400" alt="The large-number view">

## How it shows old data

A reading that looks current but isn't is the most dangerous thing a screen like this can show, so the age of the
latest reading is marked in stages, on the glucose screen and on Grok's screen alike:

<img src="img/glucose/data-age.png" alt="Current, 10 minutes, 15 minutes and 60 minutes old">

| Age of the latest reading | The screen |
|---|---|
| Up to 10 minutes | Normal. |
| From 10 minutes | The age turns orange. |
| From 15 minutes (a setting) | **Stale.** The value is gray and crossed out; arrow, change and estimate disappear; COB and IOB turn gray; **NO NEW BG** shows with how long it has been; the graph is hatched from the last reading to now. |
| From 60 minutes | The number is replaced by `---`. |

**Why readings stop.** Readings travel from the sensor to a phone, from the phone to Gluroo, and from Gluroo to the
device. When the phone is out of range of the sensor or pump, or offline, no new readings reach Gluroo. When it is
back, the phone uploads what it missed and the screen catches up by itself.

**Gluroo's re-posts.** While it has no new readings, Gluroo keeps publishing the last value every 10 to 18 minutes
with a fresh timestamp. The device ignores a reading with exactly the same value as the one before it that arrives
more than 7½ minutes after it. The age shown is the age of the last real reading.

**During a conversation** the device doesn't fetch glucose, and catches up as soon as Grok is done. The age under
the small BG keeps counting, so you can see if it is getting old.

## Looking back

<img src="img/glucose/touch-history.png" alt="Looking back at an earlier window, with the NOW button">

Swipe right on the graph to see the window before the current one, at the same length, up to 30 days back. The
label at the top shows which hours you are looking at; "Loading..." shows for a second or two while it is fetched.
Swipe left to move forward, or tap **NOW** to jump back. If you leave it, it returns to now after a minute (a
setting). The header always shows the latest data.

## The graph's curves, the estimate and the forecast

These are calculated by the device from the boluses, carbs and basal rates in Gluroo and the settings you enter.
They are **simple models**, not your pump's or Gluroo's calculations, and they will differ from both. They are there
to make timing visible, not to dose from. Grok is not given them.

- **Carbs absorbing** (pink): each carb entry absorbs along a bell curve that peaks at *carbs absorb fastest at*
  (default 60 minutes) and ends at *carb absorption time* (default 5 hours). Every meal is treated the same.
- **Insulin acting** (blue): each bolus acts along a bell curve that peaks at *insulin peak* (default 75 minutes)
  and ends at *insulin action time* (default 4 hours), plus basal above or below your schedule if you entered it.
  Multiplied by your carb ratio, so both curves are in grams of carbs per hour.
- **COB**: grams of carbs not yet absorbed, from the same carb curve.
- **Estimate**: with the forecast on, where the forecast line ends. With it off: latest BG − IOB × correction factor
  + COB × correction factor ÷ carb ratio.

### The forecast

The line right of **now** is where BG may go over the next 2 hours if nothing but the carbs and insulin on the graph
act on it. It climbs when pink is above blue, falls when blue is above pink, and ends with **HIGH** or **LOW** at the
chart's edge. When it goes under your low target, a red triangle marks its lowest point.

> [!WARNING]
> **The forecast is only as good as the carbs you log.** It depends 100% on every carb eaten being entered in
> Gluroo (or the pump). Carbs eaten but not logged are invisible to it: it sees only the insulin, so **it will show a
> false downward trend, every time**, and the "est." figure will be just as low. This includes snacks, drinks, and
> glucose tabs or juice taken to treat a low. Logging carbs that then aren't eaten shows a false rise. If carbs
> aren't logged reliably, turn the forecast off with the **Forecast BG line** setting.

<table>
<tr>
<td width="50%"><img src="img/glucose/forecast.png" alt="A late bolus: the hot pink gap pushes the forecast up, then it settles"></td>
<td width="50%"><img src="img/glucose/forecast-low.png" alt="Too much insulin on board: the forecast falls below 70 and a red triangle marks the lowest point"></td>
</tr>
<tr>
<td><b>Carbs ahead of insulin.</b> The hot pink gap pushes the line up, then the insulin catches up and it settles.</td>
<td><b>Heading low.</b> Insulin outweighs the carbs still to absorb, and the line drops below the low limit.</td>
</tr>
</table>

It leaves out the current trend, exercise, illness and everything else the curves don't model. Pump data often
reaches Gluroo late, so a recent bolus may not be counted yet; when the latest basal record is more than 20 minutes
old, the line and "est." are hidden until it catches up. It is not drawn when the reading is stale, while you look
back, or when the correction factor or carb ratio is not set.

## Everything else Grok does

Everything a Grok Bot does, described in full in the [README](../README.md#features):

- **Questions**, with web and X search. "Hey Grok, what's the weather this afternoon?"
- **Timers**: "set a 10 minute timer for pasta". Shown top right on Grok's screen; when one rings, Grok's screen
  comes up until you stop it.
- **Reminders**: "remind me at 3 pm to call the school".
- **Calendar**: meetings announced a few minutes before, and "what's on my calendar today?".
- **Lights, plugs and the rest of the smart home** through Home Assistant: "turn off the kitchen lights".
- **Music** from YouTube Music: "play some Taylor Swift", "next song", "pause the music". It pauses while Grok
  talks and carries on afterwards; hold the screen 1.5 s to pause it. Needs the music bridge (see the README).
- **Memory**: "remember that our dog is called Biscuit"; "continue our last conversation".
- **Drop-in and announcements** between Grok Bots in the home: "drop in on Kitchen", "announce that dinner is
  ready".
- **Several units in earshot**: the one that heard "Hey Grok" best answers, and the others stay quiet. Works with
  Grok Bot display and speaker units that share the house code.

Discussion mode keeps listening for a follow-up for a few seconds after each answer. "Stop", "thank you" or
"that's all" ends the conversation, and the glucose screen comes back 2 seconds later.

## Settings

Open the settings page from a phone or computer on the same WiFi: double tap the clock on the glucose screen to see
its address. Secrets (key, token, Dexcom password, calendar address, Home Assistant token, house code, music
token, settings password) are never shown again: leave the box blank to keep the saved one, or type `-` to remove
it. A saved token is only sent to the address it was entered for, so changing the Gluroo, Home Assistant or music
address, or the Dexcom username, forgets it: enter it again with the new address. Yes/no settings are radio buttons. Grok, boluses/carbs/IOB, the calendar, Home Assistant, drop-in and YouTube
Music each have a **Use …** choice: **Yes** opens their settings, **No** closes them and turns that part off,
keeping what you saved for when you turn it back on. With Grok off the device doesn't listen for "Hey Grok" or ask
you to sign in. Save applies the changes at once.

| Section | Setting | What it does | Default |
|---|---|---|---|
| Grok | xAI API key | From console.x.ai. **Sign out: Yes** removes it. | — |
| | Agent name, Voice, Extra instructions | What Grok is called on the screen, which xAI voice it uses, and anything you want it to always know about how to answer. | Grok, ara |
| | Discussion mode | Seconds to keep listening after an answer (0 = off). | 16 |
| | Listen for "Hey Grok" | No turns the wake word off; tap the microphone to talk instead. | Yes |
| | Tones, captions, web and X search | Listening tones; Grok's words on the screen; searching. | Yes |
| Clock, screen and sound | Speaker volume % | Grok's voice and the BG read-out. | 70 |
| | Brightness % (day), at night, night start and end | 0 at night turns the screen off (a touch lights it for 15 s). Grok's screen never goes below 20 % at night, so you can see it is listening. Start = end turns dimming off. | 80, 15, 22, 6 |
| | Your town | Given to Grok for weather and local questions. | — |
| | Erase what Grok remembers | Yes deletes saved facts and the last conversation when you save. | No |
| | Time zone, 24-hour clock, upside down | POSIX time zone, e.g. `CST6CDT,M3.2.0,M11.1.0`. | US Central |
| Glucose | Source | **Off**, **Gluroo** (or another Nightscout site) or **Dexcom Share**. The chosen one's settings open under it. | Off |
| | Gluroo URL, access token | From Gluroo's Global Connect. A token pasted as part of the URL (`?token=…`) is moved to the token setting. | — |
| | Dexcom username, password, where the account is | The sensor wearer's Dexcom login, not a Follow account. After a refused login the device stops trying until you save again: Dexcom locks accounts after several wrong passwords. | —, —, United States |
| | Units | mg/dL or mmol/L, on the screen only; targets stay in mg/dL. | mg/dL |
| | Low and high target | The green band and the colours, mg/dL. | 70, 180 |
| | Urgent low and high | Drawn in red. No alarm. | 55, 250 |
| | Show BG as stale after | Minutes before **NO NEW BG** (6–60). | 15 |
| | Show boluses, carbs and IOB (this and the rows below it to the forecast: Gluroo only) | No shows glucose only. | Yes |
| | Insulin action time for IOB | Only if Gluroo sends no IOB. | 300 |
| | Correction factor, carb ratio | For the estimate, the insulin curve and the forecast. The defaults are placeholders: **use your own values**, or 0 for the correction factor to hide the estimate. | 35, 5 |
| | Carb absorption time, carbs absorb fastest at | The carb curve, in minutes. | 300, 60 |
| | Insulin action time, insulin peak | The insulin curve, in minutes (action at least 2.5 × peak). | 240, 75 |
| | Scheduled basal | e.g. `0:00=0.9,6:00=1.1,12:00=1.0`. **Use your own schedule.** | — |
| | Graph shows the next 2 hours | No ends the graph at now. | Yes |
| | Forecast BG line | Read the warning above it first. | Yes |
| | Return to now after | Seconds after looking back (10–3600). | 60 |
| | Let Grok see a glucose summary | **Yes**: Grok gets the summary below (range, trend, age, IOB, carbs; never the number) and answers "how am I doing?" in its own voice. **No**: nothing about your glucose goes to xAI; asking Grok about it plays the device's own recorded read-out instead. See [Talking to Grok about glucose](#talking-to-grok-about-glucose). | No |
| Home | Calendar, Home Assistant | See the [README](../README.md#features). | — |
| Music | Music bridge address, music token | From whoever runs the bridge; the token picks the YouTube account. | — |
| Updates | Automatic updates, hour | On the **Update firmware** page (in the settings menu), not here. Installs new releases by itself when idle; see below. | off, 3 AM |
| Intercom | Device name, house code, allow drop-in | Give every Grok Bot in the home a name and the same house code. | — |
| Settings password | New password, Remove the settings password | Asked for (user name `admin`) by every page, the update page included. Forgot it? Hold the screen 6 s to open the setup hotspot: through it the pages need only the hotspot's WiFi password, shown on the screen. | none |

## Updating

Open the settings page and choose **Update firmware**. If a newer release is out, press **Download and install**;
the display restarts into it in about a minute, and keeps your settings. To have it update itself, tick
**Install new releases by itself** on the same page. It checks every day at the hour you pick, and once after it
starts. It installs only when it isn't talking, playing music, in a call or ringing an alarm, so it may wait
until later. **Check now** and these automatic updates first show a box over the screen for 30 seconds: "Updating to
v…, restarting to install it in … s", with an **Abort** button in case it's a bad time. Aborting leaves the release
for the next check. While it installs, the screen says **Updating to v…** with the progress. If a new version doesn't
work, the display goes back to the one before by itself within 10 minutes.

## Troubleshooting

| You see | What to do |
|---|---|
| A WiFi QR code | Not on WiFi yet: [join WiFi](#2-join-wifi). |
| A sign-in QR code | No xAI key, or xAI rejected it: open the settings page and paste the key. |
| Grok's screen as home, never glucose | No glucose source: pick one under **Glucose** and fill in its settings. |
| **Loading Gluroo data** or **Loading Dexcom data** | Wait a minute after saving. If it stays, check the URL, or the Dexcom region. |
| **Dexcom refused the login** | Check the username and password in the Dexcom app (the wearer's, not a follower's) and the region, and enter them again. |
| **Gluroo rejected the token** | Copy the token again from Global Connect and enter it. |
| An error such as **cannot reach Gluroo**, or an orange dot | The internet or Gluroo is down. It retries every minute and shows the last data with its age. |
| **NO NEW BG** | Gluroo has no new reading, often because the phone is away from the pump or sensor. |
| Grok doesn't hear "Hey Grok" | Check the microphone icon is gray (not red) and **Listen for "Hey Grok"** is Yes. Speak towards it from a few metres. Or tap the microphone. |
| Grok says it can't connect | The internet or xAI is down, or the xAI account is out of credit. |
| Another unit answered | With several Grok Bots, the one that heard you best answers. Speak towards the one you want. |
| No sound | Check the speaker is plugged into **SPEAKER** and the volume isn't 0. |
| Grok says it can't find a device, or the smart home isn't set up | Check the Home Assistant address and token under **Home**, and that the device is exposed to Assist in Home Assistant (**Settings → Voice assistants → Expose**). Use the name Home Assistant knows it by. |
| Grok says music isn't set up, or the bridge can't be reached | Check the bridge address and music token under **YouTube Music**, and that the bridge is running. The device reaches it over plain http, so both must be on the same home network. |
| Music stops for a few seconds between songs, or after a conversation | The bridge is fetching the next song or finding its place again. It can take up to about 15 seconds. |
| Music doesn't come back after an alarm, drop-in or announcement | It does come back once those end, after a moment. If it doesn't, say "Hey Grok, resume the music". |
| Settings page won't open | Use the IP address shown by double tapping the clock, from the same WiFi. Open it by that address or its `.local` name, typed or bookmarked: other names, and requests sent by other web pages, are refused. |
| Forgot the settings password | Hold the screen 6 s, join the setup hotspot with the password on the screen, and remove or change it on the settings page there. |
