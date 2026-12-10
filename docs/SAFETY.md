# Warnings and limitations

Please read this before you rely on Gluroo Display for anything.

## It is not a medical device

- Gluroo Display is a hobby project, offered free and **as is, without warranty of any kind** (see [LICENSE](../LICENSE)).
- It is **not approved or cleared** by the FDA or any other regulator.
- It is **not affiliated with or endorsed by** Gluroo, Freenove, Dexcom, Abbott, Tandem, Insulet, Medtronic or any other company.
- **Never make treatment decisions from it.** Dosing, correcting and eating decisions belong to the CGM, the pump and their apps, and to the care plan from your diabetes team.
- **It is not a replacement for any alarm.** Keep CGM and pump alerts turned on, and keep them on the devices that make sound.

## It has no alarms

The display shows; it does not alert. It gives **no warning** for lows, highs or lost data. It only speaks when someone taps the clock. If nobody is looking at it, it does nothing.

Sound alerts are planned (the urgent low and urgent high settings are reserved for them). Even then, treat them as an extra, never as the alarm someone depends on.

## Speech

Tapping the clock reads out the same data the screen shows, with the same delays. A spoken number is no fresher than the screen. The display says when a reading is old, and it does not read out a value more than an hour old. The voice clips were made with a speech synthesiser and each one was checked automatically by speech recognition. A clip could still sound unclear, so if a number sounds wrong, look at the screen and at the CGM app.

"Hey Gluroo" can fail to hear you, especially with background noise, and can occasionally answer something that only sounds like it. It is a convenience, not a way to get help.

## The data can be late, missing or wrong

The data passes through several links before it reaches the screen:

```
sensor → pump or phone app → phone → Gluroo's cloud → your WiFi → the display
```

Any of these can stop or slow down:

- **Phone out of range or offline.** No new readings reach Gluroo until the phone is back in range of the sensor or pump. Gluroo does not always fill in what was missed.
- **Gluroo re-posts.** While it has no new readings, Gluroo keeps re-publishing the last value with a fresh timestamp. The display recognises this pattern (a reading equal to the previous one, more than 7½ minutes later) and ignores those entries. It is a rule of thumb: an unusual pattern could get past it. Rarely, a genuine reading that happens to repeat the previous value after a missed reading is treated as a re-post, which makes the data look older, never newer.
- **Pump data arrives in batches.** Boluses and basal rates often reach Gluroo 30 to 80 minutes late. The graph and the insulin figures can be missing recent doses. The basal rate shows its age when it is more than 15 minutes old.
- **IOB has no timestamp.** Gluroo's insulin-on-board figure carries no time. The display grays it out if it could not refresh it for 10 minutes, but it cannot know how old Gluroo's own figure was.
- **The display's internet or WiFi can fail.** It keeps showing the last data it had, marked with its age. A small orange dot shows that the last fetch failed.
- **Sensor values can be wrong.** CGM readings can differ from fingersticks, especially during warm-up, compression or fast changes. The display shows what the sensor reported.

The display marks old data in stages (orange age at 10 minutes, crossed out with **NO NEW BG** at 15, hidden at 60). **Always check the age before you read the number.**

## Its own figures are rough models

Active carbs (AC), the carb and insulin curves, the hot-pink gap, the **forecast line** and the **estimated BG** are calculated by the display, not by Gluroo or the pump:

- Every meal is assumed to absorb on the same curve, whatever it was.
- The insulin curve is a generic shape from the action time and peak you enter.
- They rely on the settings you enter (correction factor, carb ratio, basal schedule). Wrong settings give wrong figures.
- The forecast and the estimate ignore the current trend, exercise, illness, stress, hormones, alcohol, site problems and everything else that changes BG.
- **The forecast depends 100% on logged carbs.** Carbs you eat but don't log (snacks, drinks, low treatments) are invisible to it, so it sees only the insulin and **shows a false downward trend every time**, with an "est." just as low. Carbs logged but not eaten show a false rise. If carbs aren't logged reliably, turn the forecast off.
- The forecast only counts the boluses and carbs Gluroo has received. Pump data often arrives late, so a recent bolus can be missing and the line will run too high.
- A forecast is not a reading. It can look like data, but nothing in it was measured.
- They differ from Gluroo's and the pump's own numbers, sometimes a lot.

Use them to understand timing, such as why a pre-bolus helps, not to choose a dose.

## Other limitations

- **Time.** The clock and hour labels come from the internet. Ages are measured in UTC, so a wrong time zone changes the clock but not the ages.
- **Units.** mmol/L is supported for display only. Targets are entered in mg/dL.
- **WiFi.** 2.4 GHz only. Networks with a sign-in page (hotels, some offices) do not work.
- **Looking back** depends on Gluroo keeping the history and answering in time. A window that fails to load says so.
- **Touch.** A missed touch can't change any data. At worst it changes the view.
- **Hardware.** It has been tested on one Freenove FNK0104N. Other boards, even other FNK0104 variants, are not supported.

## Security and privacy

- The Gluroo URL and access token give read access to the person's data. Treat them like a password.
- They are stored unencrypted in the display's flash memory. Anyone with the device and a USB cable can read them. Wipe the device (flash something else) before giving it away.
- **The settings page has no password.** Anyone on the same WiFi can open it and change the settings. They cannot read the saved token, but they could enter a different link. Keep the display on a network you trust.
- The setup hotspot is protected by the password shown on the screen while it is open. Anyone who can see the screen can join it.
- Data is fetched from Gluroo over HTTPS, with the server's certificate checked.
- The display sends nothing anywhere except requests to Gluroo, and time requests to `pool.ntp.org` and `time.google.com`.
- The microphone is off unless you turn it on. When it is on, the wake word is detected on the display; no sound is recorded, kept or sent.

## If something looks wrong

- Check the CGM or pump app. They are the reference.
- Check the age of the reading on the display.
- If in doubt, ignore the display.
- Report problems on the project's GitHub issues page. Leave out tokens, URLs and personal health data.
