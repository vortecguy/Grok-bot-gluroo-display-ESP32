# Third-party notices

Grok Bot Glucose combines two hobby projects by vortecguy: Grok Bot (the voice assistant) and Gluroo Display (the glucose screen). The code that came from Gluroo Display is MIT licensed (see [LICENSE](LICENSE)). The firmware also contains the open-source components below, compiled in from their original sources. Each full license text is in the [LICENSES](LICENSES) folder.

## Libraries

| Component | Version | Copyright | License | Full text |
|---|---|---|---|---|
| [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library) | 1.13.0 | © 2012 Adafruit Industries | BSD | [Adafruit-GFX.txt](LICENSES/Adafruit-GFX.txt) |
| [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO) (needed by Adafruit GFX) | 1.17.4 | © 2017 Adafruit Industries | MIT | [Adafruit-BusIO.txt](LICENSES/Adafruit-BusIO.txt) |
| [U8g2 for Adafruit GFX](https://github.com/olikraus/U8g2_for_Adafruit_GFX) | 1.8.0 | © 2018 olikraus | BSD 2-Clause | [U8g2-for-Adafruit-GFX-and-X11-fonts.txt](LICENSES/U8g2-for-Adafruit-GFX-and-X11-fonts.txt) |
| [ArduinoJson](https://arduinojson.org/) | 7.4.3 | © 2014-2026 Benoit Blanchon | MIT | [ArduinoJson.txt](LICENSES/ArduinoJson.txt) |
| [WiFiManager](https://github.com/tzapu/WiFiManager) | 2.0.17 | © 2015 tzapu | MIT | [WiFiManager.txt](LICENSES/WiFiManager.txt) |
| [SpeexDSP](https://github.com/xiph/speexdsp) (the echo canceller and preprocessor), bundled in `lib/speexdsp` | 1.2.1 | © 2002-2008 Jean-Marc Valin, Xiph.Org Foundation and others | BSD 3-Clause | [SpeexDSP.txt](LICENSES/SpeexDSP.txt) |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) (C), bundled in `lib/qrcodegen` | 1.8.0 | © Project Nayuki | MIT | in `lib/qrcodegen/src/qrcodegen.h` |

## Voice

The spoken clips in `src/voice/voice.bin` were synthesised with [OmniVoice](https://huggingface.co/k2-fsa/OmniVoice) (k2-fsa) through [VoiceStudio](https://github.com/debpalash/VoiceStudio), as a designed voice (no real person's voice was cloned). OmniVoice's code is Apache 2.0, but its trained model is licensed **CC BY-NC 4.0** because of its training data. The clips are therefore offered for **non-commercial use only**, like the rest of this project. Generating them again with another synthesiser (`tools/voice/make_voice.py`) removes that restriction. The clips were checked with [faster-whisper](https://github.com/SYSTRAN/faster-whisper) (MIT) and OpenAI's Whisper small.en model (MIT); neither is part of the firmware.

## Wake word

The "Hey Grok" detector runs on the device with these libraries, bundled in `lib/` (see [lib/README.md](lib/README.md)):

| Component | Copyright | License | Full text |
|---|---|---|---|
| [TensorFlow Lite Micro](https://github.com/tensorflow/tflite-micro), Espressif's port [esp-tflite-micro](https://github.com/espressif/esp-tflite-micro) 1.4.4, with [FlatBuffers](https://github.com/google/flatbuffers) | The TensorFlow Authors; Espressif Systems; Google Inc. | Apache 2.0 | [lib/tflm/LICENSE](lib/tflm/LICENSE) |
| [ESP-NN](https://github.com/espressif/esp-nn) 1.5.0 | Espressif Systems | Apache 2.0 | [lib/espnn/LICENSE](lib/espnn/LICENSE) |
| TensorFlow micro audio frontend, from [pymicro-features](https://github.com/rhasspy/pymicro-features) | The TensorFlow Authors; Michael Hansen | Apache 2.0 | [lib/microfrontend/LICENSE](lib/microfrontend/LICENSE) |
| [KISS FFT](https://github.com/mborgerding/kissfft) (in the audio frontend) | © 2003-2010 Mark Borgerding | BSD 3-Clause | in `lib/microfrontend/kissfft/kiss_fft.cc` |

The model `src/voice/hey_grok.tflite` was trained with [microWakeWord](https://github.com/kahrendt/microWakeWord) (Kevin Ahrendt, Apache 2.0) on samples from the [Piper sample generator](https://github.com/rhasspy/piper-sample-generator) (Michael Hansen, MIT) and its LibriTTS-R voice model. Training mixed in background audio from AudioSet, the Free Music Archive and MIT's room impulse responses, and microWakeWord's negative datasets, which carry a mix of licences, some non-commercial. The model is therefore for **non-commercial personal use**, like the voice clips. `tools/wake` rebuilds it.

## Fonts (through U8g2)

| Font | Used for | Copyright | License | Full text |
|---|---|---|---|---|
| X11 Helvetica (helvR, helvB) | Labels, values and messages | © 1984-1989, 1994 Adobe Systems Inc.; © 1988, 1994 Digital Equipment Corp. | X11 font permission notice | [U8g2-for-Adafruit-GFX-and-X11-fonts.txt](LICENSES/U8g2-for-Adafruit-GFX-and-X11-fonts.txt) |
| [Logisoso](http://openfontlibrary.org/font/logisoso) | The large glucose digits and the clock | Mathieu Gabiot, 2009 | SIL Open Font License 1.1 | [Logisoso-OFL-1.1.txt](LICENSES/Logisoso-OFL-1.1.txt) |

## ESP32 platform

| Component | Copyright | License | Full text |
|---|---|---|---|
| [Arduino core for the ESP32](https://github.com/espressif/arduino-esp32) 2.0.17 (PlatformIO espressif32 6.11.0) | Espressif Systems and contributors | GNU LGPL 2.1 | [LGPL-2.1.txt](LICENSES/LGPL-2.1.txt) |
| [ESP-IDF](https://github.com/espressif/esp-idf) 4.4 (bootloader, WiFi, system libraries, part of the core) | © 2015-2024 Espressif Systems (Shanghai) | Apache 2.0 | [Apache-2.0.txt](LICENSES/Apache-2.0.txt) |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (HTTPS and SHA-1, part of ESP-IDF) | © The Mbed TLS Contributors | Apache 2.0 | [Apache-2.0.txt](LICENSES/Apache-2.0.txt) |
| [lwIP](https://savannah.nongnu.org/projects/lwip/) (TCP/IP, part of ESP-IDF) | © 2001-2004 Swedish Institute of Computer Science | BSD 3-Clause | [lwIP.txt](LICENSES/lwIP.txt) |

The Arduino core is under the LGPL. The complete source and build configuration are in this repository, and `pio run` rebuilds the firmware against the core from its published source. So the firmware can be relinked with a modified core, as the LGPL requires. ESP-IDF bundles further components under their own permissive licenses; see its repository for the full list.

## Hardware reference

The ST77922 panel start-up sequence in `src/Panel.cpp` and the touch controller's register map in `src/Touch.cpp` follow Freenove's FNK0104N driver in [Freenove_ESP32_S3_Display](https://github.com/Freenove/Freenove_ESP32_S3_Display) (Libraries/FNK0104N/TFT_eSPI), © Freenove Creative Technology Co., Ltd., released under the [Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License](http://creativecommons.org/licenses/by-nc-sa/3.0/). The transfer, drawing and touch-handling code is the project's own.

The ES8311 audio codec set-up in `src/Audio.cpp` follows Espressif's es8311 driver (© 2015-2022 Espressif Systems (Shanghai) Co., Ltd., Apache 2.0, [LICENSES/Apache-2.0.txt](LICENSES/Apache-2.0.txt)); the board's audio pins come from Freenove's FNK0104N examples.

## Certificates

The firmware contains public root CA certificates, which their owners publish for anyone to install and
redistribute: GTS Root R1 and R4 and GlobalSign Root CA (`include/RootCAs.h`, for xAI and Google Calendar);
Amazon Root CA 1, Starfield Services Root Certificate Authority G2 and ISRG Root X1 and X2
(`include/NightscoutCAs.h`, for Gluroo and other Nightscout sites); ISRG Root X1 and X2
(`include/LetsEncryptCAs.h`, for Home Assistant over https).

## Online services

Grok is xAI's service, used through its realtime voice API with your own API key and under xAI's terms. Gluroo,
Google Calendar, YouTube Music (through your own bridge) and Home Assistant are reached with your own accounts. None of them is part of this project,
and none of them endorses it.
