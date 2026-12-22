// Respire - wireless breath controller (see README.md)
//
// An ESP32 reads a pressure sensor (blow / suck) and an accelerometer (tilt, taps) and sends
// MIDI control changes over WiFi to TouchOSC Bridge on a computer.
//
// The sketch is this file plus the .h files next to it, which are included once, further down,
// in this order. They are parts of the sketch, not stand-alone libraries: each one uses what was
// declared before it.
//   respire_util.h   smoothing filter, scaling, sending one MIDI control change
//   accel.h          tilt and taps (ADXL345)
//   blowsuck.h       blow and suck (XGZP6897D pressure sensor)
//   modes.h          playing modes: what breath and tilt are turned into
//   mode_*.h         one file for each playing mode
//   notes.h          how the modes that play notes choose a note
//   visualizer.h     live data for the visualizer app on a computer (tools/visualizer)
//   battery.h        battery level, on boards that bring the battery to an analog pin
//   settings.h       which settings can be changed without uploading, and how they are remembered
//   hardware_check.h what is on the analog pins and the I2C bus, http://respire.local/hardware
//   web.h            the settings page, http://respire.local/ (the page itself is in web_page.h)
//
// Last compiled with: esp32 arduino core 1.0.6, WiFiManager 2.0.17, MicroOsc 0.1.7,
// Accelerometer ADXL345 (Seeed Studio) 1.0.0
//
// CONF
// (*) = a default: the settings page (web.h) can change it without uploading, and remembers the change
bool useAccelerometerSensor = true; // switched off at boot if no ADXL345 answers
bool usePressureSensor = true;      // switched off at boot if the pressure sensor does not answer
bool useFiltering = true;           // (*) smooth the breath and tilt values with an adaptive filter (see respire_util.h):
                                    // strong smoothing while a value is held, almost none while it moves fast
float filterMinCutoff = 1.0;        // (*) Hz. Lower = steadier held notes, but slow small changes follow later
float filterBeta = 0.03;            // (*) higher = quicker response to changes, but less steady while moving
float sendHysteresis = 0.3;         // (*) a value has to move this much past the next MIDI step before it is sent,
                                    // so it does not flicker between two steps. 0 = off
bool useFineSteps = false;          // (*) true = send each value in 16384 steps instead of 128 ("14 bit" controllers:
                                    // the fine part goes on CC number + 32, see sendCCIfChanged). The receiver has to know them
bool useVisualizer = false;         // (*) true = let the visualizer app (tools/visualizer) ask for live data over WiFi
bool useWebInterface = true;        // settings page at http://respire.local/ while the device is running (see web.h)
bool debugSerial = false;           // print the values that are sent (slows everything down)
bool forcePortal = false;           // true = forget the WiFi network and open the WiFi setup page at every start
#define BOOT_BUTTON_PIN 0           // GPIO of the BOOT button on an ESP32 dev board (see checkPortalButton)

// SPEED
// breath is read as fast as the pressure sensor delivers readings, there is no fixed sample period
const unsigned long i2cClock = 400000;      // I2C bus speed in Hz. Both sensors allow 400000; use 100000 if the wiring is long or unreliable
const bool wifiLowLatency = true;           // keep the WiFi radio always awake: less delay and jitter, but it uses more power
const int pressureOversamplingMax = 1024;   // most averaging the pressure sensor may do per reading: 256, 512, 1024, 2048, 4096...
                                            // lower = faster readings but more noise. 0 = keep the sensor's factory setting
const unsigned long accelPeriod = 10;       // time between tilt / tap reads in milliseconds (the ADXL345 has new data every 10 ms)
bool debugTiming = false;                   // print the measured speed once a second

// WIFI
// none of these change anything while the network and TouchOSC Bridge are where they were at start-up
const unsigned long portalTimeout = 180;      // seconds the WiFi setup page stays open when the saved network cannot be
                                              // reached at start-up. Then the device restarts and tries the network again,
                                              // so it recovers by itself once the router is back. 0 = wait forever
const unsigned long wifiRetryPeriod = 10;     // WiFi lost while running: ask to reconnect every this many seconds until it
                                              // is back. (The ESP32 only retries by itself after some kinds of loss.) 0 = off
const unsigned long bridgeCheckPeriod = 30;   // seconds between checks, in the background, that TouchOSC Bridge is still at
                                              // the address it was found at. If it has moved, the messages follow it.
                                              // 0 = never check again
const unsigned long portalButtonHold = 3000;  // hold the BOOT button this long (milliseconds) while the device is running to
                                              // restart into the WiFi setup page. The saved network is kept. 0 = off

// LIBRARIES
#include <Arduino.h>
#include <Wire.h>
#include <WiFiManager.h>          // https://github.com/tzapu/WiFiManager
#include <WebServer.h>            // comes with the esp32 core
#include <MicroOscUdp.h>          // https://github.com/thomasfredericks/MicroOsc (once pinned to commit
                                  // a02fa6fc4cd31b91247d93e0ed5e9c989297a127; 0.1.7 also compiles)
#include <WiFiUdp.h>
#include <ESPmDNS.h>
#include <Preferences.h>

// STATE
bool wifiConnected = false;         // set once, at the end of setup()
volatile bool bridgeFound = false;  // TouchOSC Bridge was found on the network: MIDI is sent from then on
bool sendSensorData = true;         // false = paused by a single tap (or in the settings page)
int tiltMode = 0;                   // which tilts are sent: 0 off, 1 A, 2 B, 3 A and B (see accel.h). A double tap steps to the next
unsigned long lastAccelRead = 0;    // millis()
Preferences preferences;            // what is remembered across power-ups (settings.h, and "portal_once" below)

// MIDI goes out as OSC messages over UDP. MicroOsc wants a destination from the start: this
// one is only a placeholder. Nothing is sent before TouchOSC Bridge has been found, and its
// address then takes this one's place (useBridge).
IPAddress placeholderIp(192, 168, 0, 255);
const unsigned int placeholderPort = 12101;
WiFiUDP udp;
MicroOscUdp<1024> oscUdp(&udp, placeholderIp, placeholderPort);

// TouchOSC Bridge: where the messages go. A background task finds it and keeps an eye on it and
// on WiFi (see wifiWatchTask at the end of this file). What it finds is handed to loop() here:
IPAddress bridgeIp;
uint16_t bridgePort = 0;
TaskHandle_t wifiWatchHandle = NULL;
volatile bool bridgeLocated = false;      // the task located the bridge, for the first time or at another
volatile uint32_t bridgeLocatedIp = 0;    // address than before: loop() takes it over in useBridge()
volatile uint16_t bridgeLocatedPort = 0;

#include "respire_util.h"
#include "accel.h"
#include "blowsuck.h"
#include "modes.h"
#include "visualizer.h"
#include "battery.h"
#include "settings.h"
#include "hardware_check.h"
#include "web.h"

void printMidiSettings() {
  Serial.printf("playing mode: %s\n", playModes[modeActive].name);
  Serial.printf("MIDI channel %d   blow CC %d   suck CC %d   tilt A CC %d   tilt B CC %d%s\n",
                midiChannel, ccBlow, ccSuck, tiltA.cc, tiltB.cc, useFineSteps ? "   fine steps" : "");
}

// A sensor that does not answer once at start-up is not necessarily missing. When the ESP32
// restarts in the middle of an I2C exchange (a restart from the settings page, an upload), a
// sensor can still be waiting for the rest of that exchange, and the first new one fails. So a
// sensor's setup is tried a few times before the sensor is given up on.
const uint8_t sensorSetupTries = 5;
const unsigned long sensorSetupPause = 20;    // ms between two tries

bool setupWithRetries(bool (*sensorSetup)()) {
  for (uint8_t attempt = 0; attempt < sensorSetupTries; attempt++) {
    if (attempt > 0) {
      delay(sensorSetupPause);
    }
    if (sensorSetup()) {
      return true;
    }
  }
  return false;
}


void setup() {
  btStop();                         // Bluetooth is not used
  Serial.begin(115200);
  preferences.begin("respire", false);

  // what was changed in the settings page earlier (settings.h). Before the sensors are set up:
  // the dead band is used when the rest pressure is measured
  settingsLoad();
  modeSetup();
  printMidiSettings();
  tiltMode = tiltModeAtStart;
  tiltModeApplied = tiltModeAtStart;

  // the BOOT button: see checkPortalButton()
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  batterySetup();

  // I2C bus, shared by both sensors
  Wire.begin();
  Wire.setClock(i2cClock);

  // sensors: a missing one is switched off, until the next restart, instead of blocking or
  // sending garbage
  if (useAccelerometerSensor && !setupWithRetries(accelerometerSetup)) {
    Serial.println("ADXL345 not found: tilt and taps are off");
    useAccelerometerSensor = false;
  }
  // keep the tube at rest here: the rest pressure is measured during this call
  if (usePressureSensor && !setupWithRetries(pressureSensorSetup)) {
    Serial.println("Pressure sensor not found: breath is off");
    usePressureSensor = false;
  }
  Wire.setClock(i2cClock);  // again, in case a sensor library changed it

  // WiFi. WiFiManager joins the saved network. If there is none, or it cannot be reached, it
  // opens an access point called "Respire" with a setup page to choose a network, and waits there.
  WiFiManager wifiManager;

  // asked for in the settings page, or with the BOOT button while running (checkPortalButton):
  // open the WiFi setup page once
  bool portalOnce = preferences.getBool("portal_once", false);
  if (portalOnce) {
    preferences.remove("portal_once");
  }

  // on that restart the button is probably still held down: it must not erase the saved network
  if (!portalOnce && (digitalRead(BOOT_BUTTON_PIN) == LOW || forcePortal)) {
    wifiManager.resetSettings();
  }

  // the name the device answers to on the network (Respire.local), and the way TouchOSC Bridge
  // is found. Without it nothing works: start over.
  if (!MDNS.begin("Respire")) {
    Serial.println("mDNS could not be started: restarting");
    delay(3000);
    ESP.restart();
  }

  // the WiFi setup page is only about WiFi: everything else is in the settings page (web.h),
  // which is there once the device is on a network
  std::vector<const char *> portalMenu = {"wifi", "info", "exit", "sep", "update"};
  wifiManager.setMenu(portalMenu);

  wifiManager.setConnectTimeout(20);    // seconds to wait for the saved network
  // without this the device stays in the setup page forever when the router was just slow or off
  wifiManager.setConfigPortalTimeout(portalTimeout);

  // the setup page that was asked for erases nothing: closing it or letting it time out leads
  // back to the saved network
  bool connected = portalOnce ? wifiManager.startConfigPortal("Respire") : wifiManager.autoConnect("Respire");
  if (!connected) {
    Serial.println("WiFi not connected and the setup page timed out: restarting");
    delay(3000);
    ESP.restart();
  }

  if (debugSerial) {
    Serial.println("WiFi connected");
  }
  wifiConnected = true;

  // by default the radio naps between router beacons to save power, which delays messages
  if (wifiLowLatency) {
    WiFi.setSleep(false);
  }

  // background task: finds TouchOSC Bridge, brings WiFi back after a loss, and checks that the
  // bridge stays where it was found. It runs on the other processor core, so loop() never waits
  // for it. While WiFi and the bridge are fine it only looks, and changes nothing.
  xTaskCreatePinnedToCore(wifiWatchTask, "wifiWatch", 6144, NULL, 1, &wifiWatchHandle, 0);
  WiFi.onEvent(wifiIsBack, SYSTEM_EVENT_STA_GOT_IP);

  // the settings page, served beside loop() on the other processor core
  if (useWebInterface) {
    webSetup();
  }

  if (debugSerial) {
    Serial.print("local ip: ");
    Serial.println(WiFi.localIP());
  }
}

// loop() never waits: every pass checks whether a sensor has something new and sends it at once.
// Looking for TouchOSC Bridge happens beside it (wifiWatchTask). Until the bridge is found the
// sensors are read all the same, for the settings page and the visualizer, but no MIDI is sent.
void loop() {
  checkPortalButton();
  if (useWebInterface) {
    webRequests();
  }
  modeFollow();
  if (!wifiConnected) {
    return;
  }

  // is the visualizer app asking for live data?
  if (useVisualizer) {
    vizPoll();
  }

  // did the background task find TouchOSC Bridge, or find it at another address?
  if (bridgeLocated) {
    useBridge();
  }

  // what the playing mode does by the clock: the next note of an arpeggio
  modeTick();

  // breath: as fast as the sensor delivers readings
  bool newBreath = false;
  bool newAccel = false;
  if (usePressureSensor) {
    newBreath = readBreath();
  }
  // tilt and taps: no faster than the ADXL345 produces new data
  if (useAccelerometerSensor && millis() - lastAccelRead >= accelPeriod) {
    lastAccelRead = millis();
    readAccelerometer();
    newAccel = true;
  }
  if (vizActive) {
    vizSend(newBreath, newAccel);
  }
  // battery: only while the settings page is open, which is where it is shown
  if (webWatching) {
    readBattery();
  }
  if (debugTiming || vizActive || webWatching) {
    updateTiming();
  }
}

// Once a second: how fast everything really runs on this device.
// Printed with debugTiming, shown in the visualizer and in the settings page.
void updateTiming() {
  static unsigned long lastUpdate = 0;
  timingLoops++;
  unsigned long now = millis();
  unsigned long elapsed = now - lastUpdate;
  if (elapsed < 1000) {
    return;
  }
  lastUpdate = now;
  if (elapsed <= 2000) {              // longer = nobody was counting for a while: start over
    float seconds = elapsed / 1000.0f;
    rateLoops = timingLoops / seconds;
    rateReadings = timingReadings / seconds;
    rateMessages = timingMessages / seconds;
    rateErrors = timingErrors / seconds;
    if (debugTiming) {
      Serial.printf("loop passes/s: %.0f   breath readings/s: %.0f   conversion: %.2f ms   messages/s: %.0f   sensor errors/s: %.0f   visualizer: %s\n",
                    rateLoops, rateReadings, conversionTypical / 1000.0f, rateMessages, rateErrors, vizStatus());
    }
  }
  timingLoops = 0;
  timingReadings = 0;
  timingMessages = 0;
  timingErrors = 0;
}


// ---- Finding TouchOSC Bridge, and watching it and WiFi -----------------------------------
// TouchOSC Bridge announces itself on the network with Bonjour (mDNS), as the service
// "_touchoscbridge._udp". One search for it takes 3 seconds. This task does the searching. It
// runs beside loop(), on the other processor core, so loop() keeps reading the sensors, and
// playing, during a search.
//
// Until the bridge is found, it searches again and again, and takes the first usable answer.
//
// After that it watches for two things that could leave the device sending to nowhere until
// it was restarted:
//   1. WiFi drops and does not come back. The ESP32 reconnects by itself after some kinds of
//      loss (the router went silent) but not after others (the router told it to leave).
//   2. The computer with TouchOSC Bridge gets another address.
// It is careful not to disturb a setup that works:
//   - WiFi connected -> it is left alone
//   - the bridge still answers from its address -> nothing changes
//   - nobody answers (bridge closed, or a lost packet) -> nothing changes
//   - the bridge is gone from its address and one answers from another address, in two
//     searches in a row -> the messages go to the new address
//
// The task never touches the address the messages go to. It only hands what it found to
// loop() (bridgeLocated), which takes it over in useBridge().
void wifiWatchTask(void *unused) {
  bool wifiDown = false;
  unsigned long lastRetry = 0;
  unsigned long lastSearch = millis();
  uint8_t missing = 0;                // searches in a row without the bridge at its address

  for (;;) {
    // look once a second, or almost at once while the bridge has not been found yet.
    // wifiIsBack() ends the wait early.
    bool wifiJustBack = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(bridgeFound ? 1000 : 100)) > 0;
    unsigned long now = millis();

    // 1. WiFi
    if (WiFi.status() != WL_CONNECTED) {
      if (!wifiDown) {
        wifiDown = true;
        lastRetry = now;              // give the ESP32 the first period to reconnect by itself
      } else if (wifiRetryPeriod > 0 && now - lastRetry >= wifiRetryPeriod * 1000UL) {
        lastRetry = now;
        WiFi.reconnect();
      }
      missing = 0;
      continue;
    }
    wifiDown = false;

    // 2. TouchOSC Bridge. Not while loop() still has an address to take over.
    if (bridgeLocated) {
      missing = 0;
      continue;
    }
    bool known = bridgeFound;         // false = this is still the search for the bridge
    if (known) {
      // found earlier: only check now and then that it is still at its address
      if (bridgeCheckPeriod == 0) {
        missing = 0;
        continue;
      }
      if (!wifiJustBack && missing == 0 && now - lastSearch < bridgeCheckPeriod * 1000UL) {
        continue;
      }
    }

    uint32_t knownIp = known ? (uint32_t)bridgeIp : 0;
    uint16_t knownPort = known ? bridgePort : 0;
    bool stillThere = false;          // the bridge answered from the address the messages go to
    uint32_t otherIp = 0;             // an address a bridge answered from: the one to use, if any
    uint16_t otherPort = 0;
    mdns_result_t *answers = NULL;
    // one search, 3 seconds. Every address of an answer is read: a computer with several
    // network adapters answers with several addresses
    if (mdns_query_ptr("_touchoscbridge", "_udp", 3000, 20, &answers) == ESP_OK) {
      for (mdns_result_t *answer = answers; answer != NULL; answer = answer->next) {
        uint32_t firstIp = 0;
        for (mdns_ip_addr_t *a = answer->addr; a != NULL; a = a->next) {
          if (a->addr.type != IPADDR_TYPE_V4 || a->addr.u_addr.ip4.addr == 0) continue;
          if (firstIp == 0) firstIp = a->addr.u_addr.ip4.addr;
          if (known && a->addr.u_addr.ip4.addr == knownIp && answer->port == knownPort) stillThere = true;
        }
        // an answer can come without an address or a port: sending there would go nowhere
        if (firstIp != 0 && answer->port != 0) {
          otherIp = firstIp;
          otherPort = answer->port;
        }
      }
      if (answers != NULL) {
        mdns_query_results_free(answers);
      }
    }
    lastSearch = millis();

    bool take = false;
    if (!known) {
      take = (otherIp != 0);          // the first usable answer is the one
    } else if (stillThere || otherIp == 0) {
      missing = 0;
    } else if (++missing >= 2) {
      take = true;                    // gone from its address, twice in a row, and seen elsewhere
      missing = 0;
    }
    if (take) {
      bridgeLocatedIp = otherIp;
      bridgeLocatedPort = otherPort;
      bridgeLocated = true;           // loop() takes it from here, see useBridge()
    }
  }
}

// WiFi is back after a loss: check the bridge now instead of at the next period
void wifiIsBack(system_event_id_t event) {
  if (wifiWatchHandle != NULL) {
    xTaskNotifyGive(wifiWatchHandle);
  }
}

// Called from loop() when the background task has located TouchOSC Bridge, for the first time
// or at another address than before: the messages go there from now on.
void useBridge() {
  bool moved = bridgeFound;
  if (moved) {
    modeSilence();                  // the last chance to end a note where it was started
  }
  bridgeIp = IPAddress(bridgeLocatedIp);
  bridgePort = bridgeLocatedPort;
  oscUdp.setDestination(bridgeIp, bridgePort);
  // the bridge at this address has not heard the current values yet
  modeReset();
  bridgeFound = true;               // sending starts here (see sendCCIfChanged)
  bridgeLocated = false;            // the task may search again
  if (debugSerial) {
    Serial.print(moved ? "TouchOSC Bridge moved to " : "TouchOSC Bridge found at ");
    Serial.print(bridgeIp);
    Serial.print(":");
    Serial.println(bridgePort);
  }
}

// ---- BOOT button -------------------------------------------------------------------------
// Hold it for portalButtonHold milliseconds while the device is running: the device restarts
// into the WiFi setup page (network "Respire"), to choose another network without uploading.
// The settings page has a button that does the same, for when the BOOT button cannot be reached.
// Nothing is erased. If the page is left alone it closes after portalTimeout seconds and the
// device goes back to the saved network.
// (Holding the button while powering up puts an ESP32 in upload mode instead, which is why
// the check at start-up in setup() is so hard to trigger.)
void checkPortalButton() {
  static unsigned long lastCheck = 0;
  static unsigned long lowSince = 0;
  static bool wasLow = false;
  if (portalButtonHold == 0) return;
  unsigned long now = millis();
  if (now - lastCheck < 50) return;
  lastCheck = now;

  if (digitalRead(BOOT_BUTTON_PIN) == HIGH) {
    wasLow = false;
    return;
  }
  if (!wasLow) {
    wasLow = true;
    lowSince = now;
    return;
  }
  if (now - lowSince >= portalButtonHold) {
    Serial.println("BOOT button held: restarting into the WiFi setup page");
    preferences.putBool("portal_once", true);
    delay(200);
    ESP.restart();
  }
}
