// Playing modes: what breath and tilt are turned into.
//
// The sensors only measure (blowsuck.h, accel.h). What is made of the measurements is up to the
// playing mode, a setting (playMode):
//   0  controller   breath and tilt as MIDI controllers. What Respire always did, and the default.
//                   (mode_controller.h)
//   1  MPE          blowing plays a note, tilt chooses, bends and shapes it (mode_mpe.h)
//   2  MIDI notes   the controllers, plus notes any instrument can play (mode_notes.h)
//   3  arpeggio     the controllers, plus the notes of a chord one after the other, in time
//                   (mode_arp.h)
// Those that play notes share how a note is chosen: notes.h.
//
// A mode is five functions and a line in the table at the end of this file. loop() is in one
// mode at a time (modeActive), and only that mode's functions are called:
//   breath()   a new breath reading is in: blowOut and suckOut (0..127), breathState
//   tilt(n)    a new value of tilt A (n = 0) or tilt B (n = 1) is in: tilts[n].out
//   silence()  leave nothing sounding. Called when sending is paused, when the settings changed
//              and when another mode takes over
//   reset()    forget what was sent: whoever listens has not heard it. Called when the mode takes
//              over, when TouchOSC Bridge is found (again), and after silence() when the settings
//              changed
//   tick()     every pass of loop(), for what goes by the clock and not by the sensors (the
//              notes of an arpeggio). modeNoTick for a mode that has nothing of the kind
//
// To add a mode:
//   1. write its functions in a file of its own (mode_name.h), included above the table
//   2. add its line to the table. Its place in the table is its number, so add at the end:
//      the numbers of the others are remembered in the preferences
//   3. add its button, and its line in the list under the buttons, to the settings page (web_page.h)
//   4. any settings of its own go in settings.h, like all others
//
// What a mode has to look after itself:
//   - Whether it may send at all. sendCCIfChanged() checks that for controllers; anything else
//     (notes) starts only while modeMaySend() is true.
//   - silence() is also called after the settings changed. A note that is sounding has to be
//     ended with the note number and channel it was started with, so a mode remembers those
//     and does not work them out again from the settings.
//   - breath() and tilt() are called from loop(), which never waits: no delay() in a mode.
//   - A mode that plays notes says which one is sounding in noteSounding (notes.h), for the
//     settings page.
//   - A mode that plays notes lets a full blow hold its note (noteHeldNow in notes.h): first
//     thing in breath(), and while noteHeld is true it sends nothing but what goes by the clock.

struct PlayMode {
  const char *name;               // for the serial port
  uint8_t tiltsAlways;            // the tilts it uses whatever the tilt mode: bit 0 is A, bit 1 is B
  bool followsTiltMode;           // it also sends the tilts switched on with double taps (tiltMode in accel.h)
  void (*breath)();
  void (*tilt)(uint8_t which);
  void (*silence)();
  void (*reset)();
  void (*tick)();
};

uint8_t playMode = 0;             // (*) the mode asked for: its number in the table below
uint8_t modeActive = 0;           // the mode loop() is in. It follows playMode in modeFollow()
bool modeSending = true;          // sendSensorData as modeFollow() last saw it

// May something new be started right now? Not before TouchOSC Bridge is found, not while
// sending is paused, and not while one controller is being sent alone (MIDI learn).
bool modeMaySend() {
  return bridgeFound && sendSensorData && !learnRunning;
}

// ---- the modes: one file each --------------------------------------------------------------

#include "notes.h"
#include "mode_controller.h"
#include "mode_mpe.h"
#include "mode_notes.h"
#include "mode_arp.h"

// for a mode that does nothing by the clock
void modeNoTick() {
}

// ---- the modes, by number -----------------------------------------------------------------

const PlayMode playModes[] = {
  {"controller", 0, true,  controllerBreath, controllerTilt, controllerSilence, controllerReset, modeNoTick},
  {"MPE",        3, false, mpeBreath,        mpeTilt,        mpeSilence,        mpeReset,        modeNoTick},
  {"MIDI notes", 1, true,  notesBreath,      notesTilt,      notesSilence,      notesReset,      modeNoTick},
  {"arpeggio",   1, true,  arpBreath,        arpTilt,        arpSilence,        arpReset,        arpTick},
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
  return playModes[modeActive].tiltsAlways != 0;
}

bool modeFollowsTiltMode() {
  return playModes[modeActive].followsTiltMode;
}

// Which tilts are in use right now: bit 0 is A, bit 1 is B (like tiltMode)
uint8_t modeTiltsUsed() {
  return playModes[modeActive].tiltsAlways | (modeFollowsTiltMode() ? tiltMode : 0);
}

// Every pass of loop(), for what the mode does by the clock
void modeTick() {
  playModes[modeActive].tick();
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
