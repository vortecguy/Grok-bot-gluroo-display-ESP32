# Credits

Grok Bot Glucose was made by [vortecguy](https://github.com/vortecguy) by joining two hobby projects: Grok Bot, a "Hey Grok" voice assistant, and Gluroo Display, a glucose screen for a family that follows a loved one's glucose through Gluroo. It is shared for educational purposes only.

## Grok

- **[Grok](https://x.ai)** by xAI, through its realtime voice API. Grok Bot Glucose is not made, endorsed or supported by xAI.

## Data

- **[Gluroo](https://gluroo.com)**: the app that gathers CGM, pump, carb and insulin data for the whole care team, and serves it through **Global Connect** in the Nightscout format. This project only reads that link. It is not made, endorsed or supported by Gluroo.
- **[Nightscout](https://nightscout.github.io/)**: the open-source project whose API format Gluroo's Global Connect follows. The same firmware can read many Nightscout sites too.
- **Dexcom Share**: the other glucose source, read the way Dexcom's own Share apps and open-source Share clients do. This project is not made, endorsed or supported by Dexcom.
- The graph's look follows the Gluroo app's chart, so it reads the same at a glance.

## Hardware

- **[Freenove](https://freenove.com)** FNK0104N ESP32-S3 display. The panel start-up sequence and the touch register map follow Freenove's own driver ([Freenove_ESP32_S3_Display](https://github.com/Freenove/Freenove_ESP32_S3_Display), CC BY-NC-SA 3.0).

## Voice

- The spoken BG is a designed voice made with **[OmniVoice](https://huggingface.co/k2-fsa/OmniVoice)** (k2-fsa) in **[VoiceStudio](https://github.com/debpalash/VoiceStudio)**, and each clip was checked with **[faster-whisper](https://github.com/SYSTRAN/faster-whisper)**.

## Wake word

- "Hey Grok" was trained with **[microWakeWord](https://github.com/kahrendt/microWakeWord)** (Kevin Ahrendt) on voices from the **[Piper sample generator](https://github.com/rhasspy/piper-sample-generator)** (Michael Hansen), and runs on **TensorFlow Lite Micro** with Espressif's **esp-tflite-micro** and **ESP-NN**.

## Where it comes from

- **[Grok Bot](https://github.com/vortecguy/Grok-bot-ESP32)** (display edition) on the same board: the assistant, its screen, the wake word, timers, reminders, calendar, memory, drop-in and announcements. This firmware started as a copy of it.
- **[Gluroo Display](https://github.com/vortecguy/gluroo-display)**: the glucose screen, the Gluroo fetch, the stale-data rules and the spoken BG, brought across unchanged.
- **[Grok Bot speaker](https://github.com/vortecguy/Grok-bot-speaker-ESP32)**: YouTube Music, its bridge, and the echo canceller set-up.

## Sister project

- **[GlucoCube](https://github.com/vortecguy/glucocube)**: Dexcom glucose on an $11 Smart Weather Clock. Gluroo Display started from its glucose model, Nightscout parsing, root certificates and stale-data rules. The Dexcom Share client, the source cards on the settings page, ignoring readings from the future, and the page guard come from it too.
- The page guard (only this device's own name, no requests from other web pages, the wait after a wrong password) was adapted in GlucoCube from David Cintron's fork, [loudestnoise/glucocube](https://github.com/loudestnoise/glucocube) (MIT).

## Software

Built on the Arduino core for the ESP32 (Espressif), with:

- **Adafruit GFX** and **Adafruit BusIO** (Adafruit Industries): drawing.
- **U8g2 for Adafruit GFX** (olikraus): fonts, including X11 Helvetica and Mathieu Gabiot's **Logisoso** for the big digits.
- **ArduinoJson** (Benoit Blanchon): reading Gluroo's and xAI's messages.
- **QR Code generator** (Project Nayuki): the setup and sign-in QR codes.
- **WiFiManager** (tzapu): the setup hotspot and the settings page.
- **SpeexDSP** (Xiph.Org Foundation, Jean-Marc Valin and others): the echo canceller that lets "Hey Grok" be heard over music.

Licenses and copyrights: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Inspiration

- [Nightscout Clock](https://github.com/ktomy/nightscout-clock) for the Ulanzi TC001, and the many Nightscout and #WeAreNotWaiting projects that showed glucose belongs anywhere it helps.

## Thanks

To everyone who tested it at home and asked for "just one more thing": the bigger clock, the carb curve, swiping back, the NOW button, and a screen that could also answer back.
