// Playing modes: what breath and tilt are turned into.
//
// The sensors only measure (blowsuck.h, accel.h). What is made of the measurements is up to the
// playing mode, a setting (playMode):
//   0  controller   breath and tilt as MIDI controllers. What Respire always did, and the default.
//
// A mode is four functions and a line in the table at the end of this file. loop() is in one
// mode at a time (modeActive), and only that mode's functions are called:
//   breath()   a new breath reading is in: blowOut and suckOut (0..127), breathState
//   tilt(n)    a new value of tilt A (n = 0) or tilt B (n = 1) is in: tilts[n].out
//   silence()  leave nothing sounding. Called when sending is paused, when the settings changed
//              and when another mode takes over
//   reset()    forget what was sent: whoever listens has not heard it. Called when the mode takes
//              over, when TouchOSC Bridge is found (again), and after silence() when the settings
//              changed
//
// To add a mode:
//   1. write its four functions, here or in a file of its own included above the table
//   2. add its line to the table. Its place in the table is its number, so add at the end:
//      the numbers of the others are remembered in the preferences
//   3. add it to the mode list in the settings page (web_page.h)
//   4. any settings of its own go in settings.h, like all others
//
// What a mode has to look after itself:
//   - Whether it may send at all. sendCCIfChanged() checks that for controllers; anything else
//     (notes) starts only while modeMaySend() is true.
//   - silence() is also called after the settings changed. A note that is sounding has to be
//     ended with the note number and channel it was started with, so a mode remembers those
//     and does not work them out again from the settings.
//   - breath() and tilt() are called from loop(), which never waits: no delay() in a mode.

struct PlayMode {
  const char *name;               // for the serial port
  bool needsTilt;                 // true = it uses both tilts whatever the tilt mode (see tiltMode in accel.h)
  void (*breath)();
  void (*tilt)(uint8_t which);
  void (*silence)();
  void (*reset)();
};

uint8_t playMode = 0;             // (*) the mode asked for: its number in the table below
uint8_t modeActive = 0;           // the mode loop() is in. It follows playMode in modeFollow()
bool modeSending = true;          // sendSensorData as modeFollow() last saw it

// May something new be started right now? Not before TouchOSC Bridge is found, not while
// sending is paused, and not while one controller is being sent alone (MIDI learn).
bool modeMaySend() {
  return bridgeFound && sendSensorData && !learnRunning;
}

// ---- controller: breath and tilt as MIDI controllers --------------------------------------
// Every value is sent as a control change when it changes (see sendCCIfChanged in
// respire_util.h). The tilts are only sent while switched on with double taps (tiltMode).

void controllerBreath() {
  // (the values printed are in steps: 0..127, or 0..16383 with fine steps)
  if (sendCCIfChanged(ccBlow, blowOut, lastBlowSent) && debugSerial) {
    Serial.print("blowValue : ");
    Serial.println(lastBlowSent);
  }
  if (sendCCIfChanged(ccSuck, suckOut, lastSuckSent) && debugSerial) {
    Serial.print("suckValue : ");
    Serial.println(lastSuckSent);
  }
}

void controllerTilt(uint8_t which) {
  // tiltMode: 0 no tilt, 1 A, 2 B, 3 A and B. So bit 0 is A and bit 1 is B.
  if (!(tiltMode & (1 << which))) {
    return;
  }
  Tilt &tilt = tilts[which];
  float value = tilt.out;
  // a split tilt sends its two sides: the one the device is not on gets 0
  bool sent = sendCCIfChanged(tilt.cc, (value > 0) ? value : 0, tilt.lastSent);
  if (tilt.split && sendCCIfChanged(tilt.ccLow, (value < 0) ? -value : 0, tilt.lastSentLow)) {
    sent = true;
  }
  if (sent && debugSerial) {
    Serial.print(which == 0 ? "tilt A: " : "tilt B: ");
    Serial.println(value);
  }
}

// A controller that is paused keeps its last value: there is nothing to end.
void controllerSilence() {
}

// Every controller goes out again with its next reading
void controllerReset() {
  lastBlowSent = CC_NOT_SENT;
  lastSuckSent = CC_NOT_SENT;
  for (Tilt &tilt : tilts) {
    tilt.lastSent = CC_NOT_SENT;
    tilt.lastSentLow = CC_NOT_SENT;
  }
}

// ---- the modes, by number -----------------------------------------------------------------

const PlayMode playModes[] = {
  {"controller", false, controllerBreath, controllerTilt, controllerSilence, controllerReset},
};
const uint8_t playModeCount = sizeof(playModes) / sizeof(playModes[0]);

// ---- what the rest of the sketch calls -----------------------------------------------------

// The sensors, when they have a new reading
void modeBreath() {
  playModes[modeActive].breath();
}

void modeTilt(uint8_t which) {
  playModes[modeActive].tilt(which);
}

bool modeNeedsTilt() {
  return playModes[modeActive].needsTilt;
}

void modeSilence() {
  playModes[modeActive].silence();
}

void modeReset() {
  playModes[modeActive].reset();
}

// A mode number that is not in the table (saved by a newer version, say) counts as controller
uint8_t modeWanted() {
  return (playMode < playModeCount) ? playMode : 0;
}

// Call once at start-up, after the settings were loaded.
void modeSetup() {
  modeActive = modeWanted();
  modeSending = sendSensorData;
  modeReset();
}

// Call on every pass of loop(): goes over to another mode when the setting changed, and has
// the mode end what is sounding when sending is paused.
void modeFollow() {
  uint8_t wanted = modeWanted();
  if (wanted != modeActive) {
    modeSilence();
    modeActive = wanted;
    modeReset();
    if (debugSerial) {
      Serial.print("playing mode: ");
      Serial.println(playModes[modeActive].name);
    }
  }
  if (modeSending && !sendSensorData) {
    modeSilence();
  }
  modeSending = sendSensorData;
}
