# Warnings and limitations

Please read this before you rely on Grok Bot Glucose for anything.

## For educational purposes only

Grok Bot Glucose is a personal hobby project, shared so others can learn from it. It is not a product and is
**not supported in any way**: no help, fixes, updates or warranty. It is offered free and **as is, without warranty
of any kind** (see [LICENSE](../LICENSE)). Use it at your own risk.

## It is not a medical device

- It is **not approved or cleared** by the FDA or any other regulator.
- It is **not affiliated with or endorsed by** Gluroo, xAI, X, Freenove, Dexcom, Abbott, Tandem, Insulet, Medtronic,
  Tuya, Smart Life, Google, Amazon or any other company.
- **Never make treatment decisions from it.** Dosing, correcting and eating decisions belong to the CGM, the pump and
  their apps, and to the care plan from your diabetes team.
- **It is not a replacement for any alarm.** Keep CGM and pump alerts turned on, and keep them on the devices that
  make sound.

## It has no glucose alarms

The screen shows; it does not alert. It gives **no warning** for lows, highs or lost data. It speaks glucose only
when someone taps the clock or asks Grok. If nobody is looking at it or talking to it, it does nothing about
glucose.

Grok's timers and reminders are conveniences for cooking and chores. Don't use them for medication, a low
treatment re-check or anything else where a missed alert matters: they live in a device that can lose power, WiFi
or its connection to xAI without telling anyone.

## Grok is an AI in the cloud

Grok runs on xAI's servers. It can mishear you, misunderstand you, be wrong or make things up, and it can't answer
at all when the internet or xAI is down.

- **Grok is never given the glucose number.** By default it is given no glucose information at all (see Security
  and privacy). With **Let Grok see a glucose summary** turned on, the device tells Grok only
  whether the latest reading is current or old, whether it is in, above or below your target range, the trend,
  how many minutes old it is, the insulin on board and the carbs logged in the last 3 hours. This is on purpose,
  for two reasons: a language model can garble a number while sounding sure of it, and the glucose number is
  personal health information that has no need to go to a cloud AI.
- **The number is read out only by the device's own recorded voice**, straight from the data, with the same age
  rules as the screen. When you ask Grok for your number, it asks the device to play that read-out. The voice is
  clips stored in the firmware and played on the device: no text-to-speech service is used, so the number is
  never sent anywhere to be spoken, and the read-out works without internet.
- **If Grok itself ever says a glucose number, it did not come from the data.** Grok might repeat a number it heard
  someone say in the room, or guess. Look at the screen or the CGM app instead.
- Grok is told to give no insulin, dosing or treatment advice and to send you to your CGM app or care team for
  anything urgent. It could still say something that sounds like advice. Don't act on it.
- Grok can be slow to answer, and a conversation can drop. It is not a way to get help in an emergency. Call your
  local emergency number instead.

## Speech

Tapping the clock, or asking Grok for your number, reads out the same data the screen shows, with the same delays.
A spoken number is no fresher than the screen. The device says when a reading is old, and it does not read out a
value more than an hour old. The voice clips were made with a speech synthesiser and each one was checked
automatically by speech recognition. A clip could still sound unclear, so if a number sounds wrong, look at the
screen and at the CGM app.

"Hey Grok" can fail to hear you, especially with background noise, and can occasionally answer something that only
sounds like it. With several Grok Bots in earshot, the one that heard you best answers; now and then that may be
one in another room.

## The data can be late, missing or wrong

The data passes through several links before it reaches the screen:

```
sensor → pump or phone app → phone → Gluroo's cloud → your WiFi → the device
```

Any of these can stop or slow down:

- **Phone out of range or offline.** No new readings reach Gluroo until the phone is back in range of the sensor or
  pump. Gluroo does not always fill in what was missed.
- **Gluroo re-posts.** While it has no new readings, Gluroo keeps re-publishing the last value with a fresh
  timestamp. The device recognises this pattern (a reading equal to the previous one, more than 7½ minutes later)
  and ignores those entries. It is a rule of thumb: an unusual pattern could get past it. Rarely, a genuine reading
  that happens to repeat the previous value after a missed reading is treated as a re-post, which makes the data
  look older, never newer.
- **Pump data arrives in batches.** Boluses and basal rates often reach Gluroo 30 to 80 minutes late. The graph and
  the insulin figures can be missing recent doses. The basal rate shows its age when it is more than 15 minutes old.
- **IOB has no timestamp.** Gluroo's insulin-on-board figure carries no time. The device grays it out if it could
  not refresh it for 10 minutes, but it cannot know how old Gluroo's own figure was.
- **Glucose fetches pause during a conversation with Grok**, so the two don't compete for memory and the network.
  They catch up as soon as the conversation ends. The BG on Grok's screen can therefore be a few minutes older than
  usual during a long conversation; its age is always shown under it.
- **The device's internet or WiFi can fail.** It keeps showing the last data it had, marked with its age. A small
  orange dot shows that the last fetch failed.
- **Sensor values can be wrong.** CGM readings can differ from fingersticks, especially during warm-up, compression
  or fast changes. The device shows what the sensor reported.

The device marks old data in stages (orange age at 10 minutes, crossed out with **NO NEW BG** at 15, hidden at 60).
The small BG on Grok's screen follows the same stages. **Always check the age before you read the number.**

## Its own figures are rough models

Carbs on board (COB), the carb and insulin curves, the hot-pink gap, the **forecast line** and the **estimated BG** are
calculated by the device, not by Gluroo or the pump:

- Every meal is assumed to absorb on the same curve, whatever it was.
- The insulin curve is a generic shape from the action time and peak you enter.
- They rely on the settings you enter (correction factor, carb ratio, basal schedule). Wrong settings give wrong
  figures.
- The forecast and the estimate ignore the current trend, exercise, illness, stress, hormones, alcohol, site
  problems and everything else that changes BG.
- **The forecast depends 100% on logged carbs.** Carbs you eat but don't log (snacks, drinks, low treatments) are
  invisible to it, so it sees only the insulin and **shows a false downward trend every time**, with an "est." just
  as low. Carbs logged but not eaten show a false rise. If carbs aren't logged reliably, turn the forecast off.
- The forecast only counts the boluses and carbs Gluroo has received. Pump data often arrives late, so a recent
  bolus can be missing and the line will run too high.
- A forecast is not a reading. It can look like data, but nothing in it was measured.
- They differ from Gluroo's and the pump's own numbers, sometimes a lot.

Use them to understand timing, such as why a pre-bolus helps, not to choose a dose. Grok is not given the forecast
or the estimate.

## Other limitations

- **Time.** The clock and hour labels come from the internet. Ages are measured in UTC, so a wrong time zone changes
  the clock but not the ages.
- **Units.** mmol/L is supported for display only. Targets are entered in mg/dL.
- **WiFi.** 2.4 GHz only. Networks with a sign-in page (hotels, some offices) do not work.
- **Looking back** depends on Gluroo keeping the history and answering in time. A window that fails to load says so.
- **Touch.** A missed touch can't change any data. At worst it changes the view or starts or ends a conversation.
- **Hardware.** It has been tested on one Freenove FNK0104N. Other boards, even other FNK0104 variants, are not
  supported.

## Security and privacy

**Your glucose number stays on the device.** It comes from Gluroo or Dexcom and is shown and spoken on the device
only. It is never sent to xAI, either to Grok or to be read out: the spoken number is played from recorded clips
in the firmware.

**By default xAI gets no glucose information at all.** With **Let Grok see a glucose summary** set to **No** (the
default), Grok gets no summary either: when you ask about your glucose, it can only ask the device to play its own
recorded read-out. Nothing from Gluroo or Dexcom reaches xAI. Words spoken aloud during a conversation are still
sent, like any speech, so don't read numbers out to Grok yourself. Only if you set it to **Yes** does xAI get the
summary in the table below (in or out of range, trend, age, insulin on board, carbs) when you ask about your
glucose.

**What leaves the device:**

| To | What | When |
|---|---|---|
| Gluroo (or your Nightscout site) | Requests for the readings, treatments and basal rates, with your access token | About every 5 minutes, and when you look back, if it is the glucose source |
| Dexcom (`share2.dexcom.com`, or `shareous1.dexcom.com` outside the US) | The Dexcom username and password to log in, then requests for the readings | About every 5 minutes, and when you look back, if it is the glucose source |
| xAI | Your voice and Grok's answer, the agent name, your town, saved facts, and the glucose summary above (never the number; only with **Let Grok see a glucose summary** set to Yes, off by default) | Only during a conversation, which starts with "Hey Grok", a tap, a timer, a reminder or a meeting |
| xAI | The last conversation's transcript | Only when you ask Grok to continue it |
| Google Calendar | A request for your calendar's secret address | Every 10 minutes, if set |
| Home Assistant | Your smart home commands | When you ask Grok to control them, if set |
| Your music bridge | What you ask to play, and this device's token; the bridge then reaches YouTube Music with its account | When you ask for music, and while it plays |
| Other Grok Bots on your network | Drop-in audio, announcements and wake word claims, encrypted with your house code | When used |
| GitHub Pages (`vortecguy.github.io`) | A request for the newest release (`latest.json`), and its download when one is installed. Nothing about you or your readings | When automatic updates are on, once after starting and once a day; and from your browser when you open the update page |
| `pool.ntp.org`, `time.google.com` | Time requests | Now and then |

- **The microphone.** "Hey Grok" is recognised on the device itself. Until it is heard, sound goes straight into the
  detector and is dropped: nothing is recorded, kept or sent. From the wake word until the conversation ends, your
  voice is sent to xAI. The microphone icon is green while that is happening. Tap the icon on Grok's screen to
  mute it; it then shows red with a slash.
- **Secrets.** The Gluroo URL and token give read access to the person's data, the Dexcom login gives full access
  to the wearer's Dexcom account, the Home Assistant token controls your home, and the xAI key can run up charges
  on your xAI account. Treat them like passwords. They are entered on the settings page only and stored
  unencrypted in the device's flash memory. Anyone with the device and a USB cable can read them. Wipe the device
  (flash something else) before giving it away.
- **A secret only goes where it was entered for.** Changing the Gluroo, Home Assistant or music address, or the
  Dexcom username, forgets the saved token or password, so nobody can point the device at a server of their own
  and have it send the old one there.
- **Set a settings password.** Without one, anyone on the same WiFi can open the settings and update pages, change
  the settings and upload firmware. They cannot read the saved secrets, but they could enter different ones. With
  one, every page asks for it, and after a wrong one the device waits before checking the next (longer after
  several). It is sent by the browser over plain http on your network, and kept on the device only as a salted
  hash. Through the setup hotspot (hold the screen 6 s) no settings password is asked, so someone who can touch
  the device can always get back in.
- **Other web pages can't use it.** A page you visit can't send settings or firmware to the device, or reach it
  under another name (DNS rebinding): requests must use its IP address or its `.local` name and come from its own
  pages. Its pages can't be shown inside another site's page.
- The setup hotspot is protected by the password shown on the screen while it is open. Anyone who can see the
  screen can join it.
- Gluroo, xAI, Google and Home Assistant over https are reached with the server's certificate checked. The music
  bridge is reached over plain http, so keep it on your home network.
- What Grok remembers (saved facts and the last conversation) is stored on the device. "Erase what Grok remembers"
  on the settings page deletes it. What xAI keeps of a conversation is set by xAI's own terms.

## If something looks wrong

- Check the CGM or pump app. They are the reference.
- Check the age of the reading on the screen.
- If in doubt, ignore the device.
