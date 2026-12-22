// Settings page: http://respire.local/ (or the device's address) while the device is running
//
// Open it in a browser on the same network. It shows what the device is doing right now and
// lets the settings of settings.h be changed, the rest pressure be measured again, the tilt
// positions be taken, and the device be sent back to the WiFi setup page. The page itself is
// in web_page.h.
//
// The web server runs beside loop(), on the other processor core, so loop() never waits for a
// browser. The two share work like this:
//   - a changed setting is written straight into its variable (one number at a time) and saved
//   - anything that touches a sensor, or values loop() is in the middle of using, is only asked
//     for here (the "ask" flags below) and carried out by loop() itself, in webRequests()
//
// While the page is open in a browser the device does a little more: it answers the page about
// four times a second, and it reads the accelerometer even when tilt is off. Saving writes to
// the flash memory, which holds everything up for a moment. Close the page for playing.
//
//   GET  /           the page
//   GET  /state      live values, as JSON
//   GET  /settings   the settings, as JSON
//   POST /save       new values for some or all settings (key=value&key=value)
//   POST /do         what=rest | peaks | sending | tilt | learn | wifi | restart | defaults
//                    (tilt comes with position=0 to 5: which one to take, see tiltPosition() in accel.h.
//                    learn comes with control=0 to 5: which controller to send alone, see learnControlCC())
//   GET  /hardware   what is on the analog pins and on the I2C bus, as text (see hardware_check.h)

#include "web_page.h"

const unsigned long webWatchTimeout = 3000;   // ms without a question from the page before it counts as closed
const unsigned long webAnswerWait = 6000;     // ms the page waits for loop() to measure the rest pressure
const unsigned long webTiltWait = 3000;       // ... and to take a tilt position
const unsigned long webLearnWait = 3000;      // ... and to send one controller alone

WebServer webServer(80);
unsigned long webLastState = 0;               // millis() of the last /state
uint8_t tiltModeApplied = 0;                  // the "tilt after power-up" setting that loop() has acted on

// asked for by the page, carried out by loop()
volatile bool askApplySettings = false;
volatile bool askMeasureRest = false;
volatile bool askResetPeaks = false;
volatile bool askToggleSending = false;
volatile bool restMeasuredOk = false;         // result of the last askMeasureRest
volatile uint8_t askTakeTilt = 0;             // 1 to 6: take the tilt position with this number - 1. 0: nothing asked
volatile bool tiltTakenOk = false;            // result of the last askTakeTilt
volatile bool askHardwareCheck = false;
volatile uint8_t askLearn = 0;                // 1 to 6: send the controller with this number - 1 alone. 0: nothing asked
bool learnAsked = false;                      // loop() has started the sweep that askLearn asks for

// ---- loop() side ---------------------------------------------------------------------------

// Settings were changed: let them take effect.
void applySettings() {
  applyRestBand();
  for (Tilt &tilt : tilts) {
    tilt.prepare();                             // its positions may be gone ("defaults")
    tilt.smooth.reset();                        // split or not: its value may mean something else now
  }
  // what is sounding was started with the earlier settings, and a new CC number or channel has
  // not heard the current values yet. (Another playing mode is gone over to in modeFollow().)
  modeSilence();
  modeReset();
  // only when this setting itself changed: otherwise the mode chosen with double taps stays
  if (tiltModeAtStart != tiltModeApplied) {
    tiltModeApplied = tiltModeAtStart;
    tiltMode = tiltModeAtStart;
  }
  if (!useVisualizer) {
    vizActive = false;
  }
  batteryRestart();                             // another pin or ratio, perhaps
}

// The controllers that can be sent alone, for MIDI learn (see learnStart() in respire_util.h):
// 0 blow, 1 suck, 2 tilt A, 3 tilt B, 4 the low side of tilt A, 5 the low side of tilt B
const uint8_t learnControlCount = 6;

uint8_t learnControlCC(uint8_t number) {
  switch (number) {
    case 0:  return ccBlow;
    case 1:  return ccSuck;
    case 2:  return tiltA.cc;
    case 3:  return tiltB.cc;
    case 4:  return tiltA.ccLow;
    default: return tiltB.ccLow;
  }
}

// What the device believes it last sent on that controller
uint16_t &learnControlLastSent(uint8_t number) {
  switch (number) {
    case 0:  return lastBlowSent;
    case 1:  return lastSuckSent;
    case 2:  return tiltA.lastSent;
    case 3:  return tiltB.lastSent;
    case 4:  return tiltA.lastSentLow;
    default: return tiltB.lastSentLow;
  }
}

// Call on every pass of loop(): carry out what the page asked for.
void webRequests() {
  if (askApplySettings) {
    askApplySettings = false;
    applySettings();
  }
  if (askMeasureRest) {
    restMeasuredOk = usePressureSensor && remeasureRest();
    askMeasureRest = false;                     // the page is waiting for this
  }
  if (askResetPeaks) {
    askResetPeaks = false;
    resetPeaks();
  }
  if (askToggleSending) {
    askToggleSending = false;
    sendSensorData = !sendSensorData;           // what a single tap does
  }
  if (askTakeTilt != 0) {
    if (tiltTake == TILT_TAKE_IDLE) {
      tiltTakeStart(askTakeTilt - 1);           // readAccelerometer() does the measuring
    } else if (tiltTake != TILT_TAKE_RUNNING) { // and has finished it
      tiltTakenOk = (tiltTake == TILT_TAKE_DONE);
      if (tiltTakenOk) {
        float *position = tiltPosition(tiltTakeNumber);
        for (uint8_t i = 0; i < 3; i++) {
          settingStoreOf(&position[i]);
        }
      }
      tiltTake = TILT_TAKE_IDLE;
      askTakeTilt = 0;                          // the page is waiting for this
    }
  }
  if (askHardwareCheck) {
    hardwareCheck();
    askHardwareCheck = false;                   // the browser is waiting for this
  }
  if (askLearn != 0) {
    if (!learnAsked) {
      learnAsked = true;
      modeSilence();                            // a note ends before the sweep, not during it
      // everything else stays quiet from here on, until "Resume" or a tap: a program that is
      // learning must not hear another controller right after this one
      sendSensorData = false;
      learnStart(learnControlCC(askLearn - 1));
    } else if (!learnRunning) {                 // the sweep is over
      // the receiver now has 0 on this controller: its real value is due again once sending is back on
      learnControlLastSent(askLearn - 1) = CC_NOT_SENT;
      learnAsked = false;
      askLearn = 0;                             // the page is waiting for this
    }
  }
  learnStep();
}

// ---- web server side -----------------------------------------------------------------------

// Restart a moment later, so that the page still gets its answer first
void restartSoon(void *unused) {
  delay(1500);
  ESP.restart();
}

void webAnswer(bool ok, const char *message) {
  String json = "{\"ok\":";
  json += ok ? "true" : "false";
  json += ",\"message\":\"";
  json += message;                              // our own texts: no quotes or backslashes in them
  json += "\"}";
  webServer.send(200, "application/json", json);
}

// Changes are only taken from the page itself, which sends this header with each of them.
// Another web site open in the same browser cannot add it, so it cannot change anything here.
bool webFromPage() {
  if (webServer.hasHeader("X-Respire")) return true;
  webServer.send(403, "text/plain", "changes are only taken from the settings page");
  return false;
}

// The number written in a field, or false if it is not one. An empty field is not 0.
bool webNumber(const String &text, float &value) {
  const char *start = text.c_str();
  if (*start == 0) return false;
  char *end;
  value = strtof(start, &end);
  return *end == 0 && !isnan(value) && !isinf(value);
}

void webSendPage() {
  webServer.send_P(200, "text/html; charset=utf-8", webPage);
}

void webSendState() {
  webLastState = millis();
  webWatching = true;
  // which tilt positions are set: one bit each, bit 0 for position 0 (see tiltPosition)
  uint8_t positionsSet = 0;
  for (uint8_t number = 0; number < tiltPositionCount; number++) {
    if (tiltPositionIsSet(tiltPosition(number))) {
      positionsSet |= 1 << number;
    }
  }
  char json[896];
  snprintf(json, sizeof(json),
           "{\"bridge\":%d,\"sending\":%d,\"pressureOn\":%d,\"accelOn\":%d,"
           "\"pressure\":%.3f,\"restLow\":%.3f,\"restHigh\":%.3f,"
           "\"blow\":%.1f,\"suck\":%.1f,\"peakBlow\":%.2f,\"peakSuck\":%.2f,"
           "\"ax\":%.2f,\"ay\":%.2f,\"az\":%.2f,"
           "\"tiltA\":%.1f,\"tiltB\":%.1f,\"tiltMode\":%d,\"positionsSet\":%d,"
           "\"usableA\":%d,\"usableB\":%d,\"arcA\":%.0f,\"arcB\":%.0f,"
           "\"splitA\":%d,\"splitB\":%d,\"restA\":%.0f,\"restB\":%.0f,\"rate\":%.0f,"
           "\"battery\":%.2f,\"batteryOk\":%d,\"batteryPercent\":%.0f,\"batteryLow\":%d,"
           "\"mode\":%d,\"tiltsUsed\":%d,\"note\":%d,\"velocity\":%d,\"held\":%d}",
           bridgeFound, sendSensorData, usePressureSensor, useAccelerometerSensor,
           lastReading, restLow, restHigh,
           blowOut, suckOut, peakBlow, peakSuck,
           accelG[0], accelG[1], accelG[2],
           tiltA.out, tiltB.out, tiltMode, positionsSet,
           tiltA.usable, tiltB.usable, tiltA.arc * RAD_TO_DEG, tiltB.arc * RAD_TO_DEG,
           tiltA.split, tiltB.split, tiltA.restAt * RAD_TO_DEG, tiltB.restAt * RAD_TO_DEG,
           rateReadings,
           batteryMeasured ? batteryVolts : 0.0f, batteryFound(), batteryPercent(), batteryLow(),
           modeActive, modeTiltsUsed(), noteSounding, noteSoundingVelocity, noteHeld);
  webServer.send(200, "application/json", json);
}

// The report of hardware_check.h. It is written by loop() and only read here once loop() has
// said that it is complete.
void webSendHardware() {
  askHardwareCheck = true;
  unsigned long asked = millis();
  while (askHardwareCheck && millis() - asked < webAnswerWait) {
    delay(10);
  }
  if (askHardwareCheck) {
    webServer.send(503, "text/plain", "The device is busy. Try again in a moment.\n");
  } else {
    webServer.send(200, "text/plain; charset=utf-8", hardwareReport);
  }
}

void webSendSettings() {
  String json = "{";
  char number[24];
  for (uint8_t i = 0; i < settingCount; i++) {
    if (i > 0) json += ',';
    json += '"';
    json += settings[i].key;
    json += "\":";
    snprintf(number, sizeof(number), "%.4g", settingGet(settings[i]));
    json += number;
  }
  json += '}';
  webServer.send(200, "application/json", json);
}

// Take over every field that holds a valid value, and name the others in the answer.
// Only what really changed is written to the flash memory.
void webSave() {
  if (!webFromPage()) return;
  String refused = "";
  bool changed = false;
  for (uint8_t i = 0; i < settingCount; i++) {
    const Setting &s = settings[i];
    if (!webServer.hasArg(s.key)) continue;
    float value;
    if (!webNumber(webServer.arg(s.key), value) || !settingValid(s, value)) {
      if (refused.length() > 0) refused += ',';
      refused += '"';
      refused += s.key;
      refused += '"';
      continue;
    }
    if (value != settingGet(s)) {
      settingSet(s, value);
      settingStore(s);
      changed = true;
    }
  }
  if (changed) {
    askApplySettings = true;
  }
  webServer.send(200, "application/json", "{\"ok\":true,\"refused\":[" + refused + "]}");
}

void webDo() {
  if (!webFromPage()) return;
  String what = webServer.arg("what");

  if (what == "rest") {
    if (!usePressureSensor) {
      webAnswer(false, "There is no pressure sensor.");
      return;
    }
    askMeasureRest = true;
    unsigned long asked = millis();
    while (askMeasureRest && millis() - asked < webAnswerWait) {
      delay(10);
    }
    if (askMeasureRest) {
      webAnswer(false, "The device is busy. It will measure as soon as it can.");
    } else if (restMeasuredOk) {
      webAnswer(true, "Rest pressure measured.");
    } else {
      webAnswer(false, "Not measured: the pressure was not steady. Leave the tube alone and try again.");
    }

  } else if (what == "peaks") {
    askResetPeaks = true;
    webAnswer(true, "Forgotten. Blow and suck as hard as you will when playing.");

  } else if (what == "sending") {
    bool nowSending = !sendSensorData;
    askToggleSending = true;
    webAnswer(true, nowSending ? "Sending again." : "Paused.");

  } else if (what == "tilt") {
    String number = webServer.arg("position");
    if (number.length() != 1 || number[0] < '0' || number[0] >= '0' + tiltPositionCount) {
      webAnswer(false, "Unknown request.");
      return;
    }
    if (!useAccelerometerSensor) {
      webAnswer(false, "There is no accelerometer.");
      return;
    }
    if (askTakeTilt != 0) {
      webAnswer(false, "The device is still busy with the last position. Try again in a moment.");
      return;
    }
    askTakeTilt = (number[0] - '0') + 1;
    unsigned long asked = millis();
    while (askTakeTilt != 0 && millis() - asked < webTiltWait) {
      delay(10);
    }
    if (askTakeTilt != 0) {
      webAnswer(false, "The device is busy. It will take the position as soon as it can.");
    } else if (tiltTakenOk) {
      webAnswer(true, "Position taken.");
    } else {
      webAnswer(false, "Not taken: the device was moving. Hold it still and try again.");
    }

  } else if (what == "learn") {
    String number = webServer.arg("control");
    if (number.length() != 1 || number[0] < '0' || number[0] >= '0' + learnControlCount) {
      webAnswer(false, "Unknown request.");
      return;
    }
    if (!bridgeFound) {
      webAnswer(false, "TouchOSC Bridge has not been found yet, so nothing can be sent.");
      return;
    }
    if (askLearn != 0) {
      webAnswer(false, "The device is still busy with the last one. Try again in a moment.");
      return;
    }
    uint8_t control = number[0] - '0';
    uint8_t cc = learnControlCC(control);
    askLearn = control + 1;
    unsigned long asked = millis();
    while (askLearn != 0 && millis() - asked < webLearnWait) {
      delay(10);
    }
    if (askLearn != 0) {
      webAnswer(false, "The device is busy. It will send as soon as it can.");
    } else {
      char text[128];
      snprintf(text, sizeof(text), "CC %d was sent alone. Everything else is paused: press Resume "
                                   "when the program has learned it.", cc);
      webAnswer(true, text);
    }

  } else if (what == "defaults") {
    settingsReset();
    askApplySettings = true;
    webAnswer(true, "Every setting is back to its default.");

  } else if (what == "wifi") {
    // the same as holding the BOOT button, see checkPortalButton() in respire.ino
    preferences.putBool("portal_once", true);
    webAnswer(true, "Restarting. Connect to the WiFi network called Respire to choose a network. "
                    "Left alone, the device is back on its own network after a few minutes.");
    xTaskCreate(restartSoon, "restartSoon", 2048, NULL, 1, NULL);

  } else if (what == "restart") {
    webAnswer(true, "Restarting. Reload this page in a moment.");
    xTaskCreate(restartSoon, "restartSoon", 2048, NULL, 1, NULL);

  } else {
    webAnswer(false, "Unknown request.");
  }
}

// The web server's own task. Between two browsers it sleeps, 2 ms at a time.
void webTask(void *unused) {
  for (;;) {
    webServer.handleClient();
    if (webWatching && millis() - webLastState > webWatchTimeout) {
      webWatching = false;                      // the page was closed
    }
    delay(2);
  }
}

// Call once WiFi is connected.
void webSetup() {
  static const char *wantedHeaders[] = {"X-Respire"};
  webServer.collectHeaders(wantedHeaders, 1);
  webServer.on("/", HTTP_GET, webSendPage);
  webServer.on("/state", HTTP_GET, webSendState);
  webServer.on("/settings", HTTP_GET, webSendSettings);
  webServer.on("/hardware", HTTP_GET, webSendHardware);
  webServer.on("/save", HTTP_POST, webSave);
  webServer.on("/do", HTTP_POST, webDo);
  webServer.onNotFound([]() {
    webServer.send(404, "text/plain", "not found");
  });
  webServer.begin();
  MDNS.addService("http", "tcp", 80);
  xTaskCreatePinnedToCore(webTask, "web", 8192, NULL, 1, NULL, 0);

  Serial.print("settings page: http://respire.local/  or  http://");
  Serial.print(WiFi.localIP());
  Serial.println("/");
}
