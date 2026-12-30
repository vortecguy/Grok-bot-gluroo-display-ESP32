// Firmware updates over WiFi, by hand from the settings page or by themselves.
//
// "Update firmware" in the settings menu opens /firmware. It shows this device's version, checks the project site
// for a newer release (firmware/latest.json on GitHub Pages, published with each release) and installs it with one
// button, or takes a file picked by hand. It also turns automatic updates on and off.
//
// The flash has two program slots (app0 and app1). An update is written into the slot that isn't running, checked
// (an ESP32-S3 app image carrying this firmware's ID text, and for a download its size and SHA-256), and the device
// restarts into it. A new version starts on trial: if it crashes before it has proved itself, the bootloader goes
// back to the previous one, and if it hasn't within 10 minutes (online, and the glucose fetched when a Gluroo
// link is set), it goes back itself. Settings are kept either way.
//
// Automatic updates (off until turned on, on the page): a check once after starting and once a day at the hour
// set. A newer release is installed when nothing is going on (no conversation, music, call or alarm): after 30
// seconds on the screen with an Abort button, the device notes it and restarts, then downloads it early in the next start-up, before the audio, Grok and the glucose
// take their memory. A release that went back after an automatic update isn't tried again; a newer one is.
#pragma once

#include <Arduino.h>
#include <WebServer.h>

namespace firmware {

// Shows a line on the screen while an update installs: a title and a line under it.
using Show = void (*)(const char* title, const char* line);

// From setup(), once the screen works and before the rest starts: installs the release an automatic update
// restarted for, while the most memory is free. Restarts into it when it installs; returns otherwise (WiFi may
// then be up already).
void installPending(Show show);

// Registers /firmware (the page, the upload, /firmware/status and /firmware/auto). Also takes over WiFiManager's
// own /update and /u, which would install any file unchecked. Call from WiFiManager's web server callback.
void addRoutes(WebServer& server, Show show);

bool updating();  // an upload is being written

// A newer release is about to install: true for the 30 seconds before the restart, with its version and the
// seconds left, for the screen with the Abort button.
bool countingDown(String& version, int& secondsLeft);
// The Abort button: no restart; the release is offered again at the next check.
void abortInstall();

// From the main loop. working: this version is doing its job (online, and the glucose fetched when a link is
// set), which confirms a version on trial. idle: nothing is going on that a restart would cut off.
void loop(bool working, bool idle, Show show);

}  // namespace firmware
