# Host-side screen previews: make -C test/host preview  (run `pio pkg install` once first for .pio/libdeps).
ROOT := ../..
LIBS := $(ROOT)/.pio/libdeps/fnk0104n
GFX := $(LIBS)/Adafruit GFX Library
U8 := $(LIBS)/U8g2_for_Adafruit_GFX/src
QR := $(ROOT)/lib/qrcodegen/src
CXX ?= c++
CXXFLAGS := -DARDUINO=100 -std=c++17 -O1 -Wall -Wno-unused-function -Istubs -I"$(GFX)" -I"$(U8)" -I$(QR) -I$(ROOT)/src

.PHONY: preview
preview: build/preview
	./build/preview
	cd build && for f in *.ppm; do sips -s format png "$$f" --out "$${f%.ppm}.png" >/dev/null; done

build/preview: preview.cpp $(ROOT)/src/Ui.cpp $(ROOT)/src/Ui.h | build
	cc -O1 -I"$(U8)" -c "$(U8)/u8g2_fonts.c" -o build/u8g2_fonts.o
	cc -O1 -c $(QR)/qrcodegen.c -o build/qrcodegen.o
	$(CXX) $(CXXFLAGS) preview.cpp $(ROOT)/src/Ui.cpp "$(GFX)/Adafruit_GFX.cpp" "$(U8)/U8g2_for_Adafruit_GFX.cpp" build/u8g2_fonts.o build/qrcodegen.o -o $@

build:
	mkdir -p build

# Spoken glucose answers as WAV files, from src/voice/voice.bin: make -C test/host speech
.PHONY: speech
speech: build/speech
	./build/speech

build/speech: speech.cpp $(ROOT)/src/Speech.h $(ROOT)/src/Adpcm.h $(ROOT)/src/VoiceClips.h $(ROOT)/src/voice/voice.bin | build
	$(CXX) -std=c++17 -O1 -Wall -Istubs -I$(ROOT)/src speech.cpp -o $@

# Both screens together (the glucose screen with Grok's microphone, Grok's screen with the BG badge):
# make -C test/host combined
.PHONY: combined
combined: build/combined
	./build/combined
	cd build && for f in c*.ppm; do sips -s format png "$$f" --out "$${f%.ppm}.png" >/dev/null; done

build/combined: combined_preview.cpp $(ROOT)/src/Render.cpp $(ROOT)/src/Render.h $(ROOT)/src/Ui.cpp $(ROOT)/src/Ui.h | build
	cc -O1 -I"$(U8)" -c "$(U8)/u8g2_fonts.c" -o build/u8g2_fonts.o
	cc -O1 -c $(QR)/qrcodegen.c -o build/qrcodegen.o
	$(CXX) $(CXXFLAGS) combined_preview.cpp $(ROOT)/src/Render.cpp $(ROOT)/src/Ui.cpp "$(GFX)/Adafruit_GFX.cpp" "$(U8)/U8g2_for_Adafruit_GFX.cpp" build/u8g2_fonts.o build/qrcodegen.o -o $@

# The glucose screen on its own (gluroo-display's previews), into build/glucose/: make -C test/host glucose
.PHONY: glucose
glucose: build/glucose_preview
	mkdir -p build/glucose
	./build/glucose_preview
	cd build/glucose && for f in *.ppm; do sips -s format png "$$f" --out "$${f%.ppm}.png" >/dev/null; done

build/glucose_preview: glucose_preview.cpp $(ROOT)/src/Render.cpp $(ROOT)/src/Render.h $(ROOT)/src/Glucose.h $(ROOT)/src/Treatments.h $(ROOT)/src/Basal.h | build
	cc -O1 -I"$(U8)" -c "$(U8)/u8g2_fonts.c" -o build/u8g2_fonts.o
	$(CXX) $(CXXFLAGS) glucose_preview.cpp $(ROOT)/src/Render.cpp "$(GFX)/Adafruit_GFX.cpp" "$(U8)/U8g2_for_Adafruit_GFX.cpp" build/u8g2_fonts.o -o $@

# The glucose sources (Dexcom Share, Nightscout) and the page guard: make -C test/host sources
AJ := $(LIBS)/ArduinoJson/src
.PHONY: sources
sources: build/source_test
	./build/source_test

build/source_test: source_test.cpp $(ROOT)/src/DexcomParse.h $(ROOT)/src/NightscoutParse.h $(ROOT)/src/WebGuard.h $(ROOT)/src/Glucose.h | build
	$(CXX) -std=c++17 -O1 -Wall -I"$(AJ)" -I$(ROOT)/src source_test.cpp -o $@
