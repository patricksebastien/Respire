// Playing mode "MIDI notes": everything the controller mode sends, plus notes.
// For any instrument that plays MIDI notes; it does not have to know MPE. Included from modes.h.
//
//   blowing starts   note on. Which note: where tilt A is along the notes. Its velocity: how
//                    hard the blow starts (see notes.h for both)
//   blow, suck       their controllers, exactly as in the controller mode (mode_controller.h).
//                    The blow controller is CC 2, breath, unless it was changed: what wind sounds
//                    listen to for how loud they are
//   blow             while a note sounds, also its aftertouch (channel aftertouch), unless that
//                    is switched off (notesAftertouch): many instruments that take no notice of
//                    the breath controller do follow aftertouch
//   tilt A           moving it to another note while blowing plays that note, tied to the one
//                    before: the new note starts before the old one ends. Its velocity is how
//                    hard the blow is at that moment
//   tilt A, tilt B   their controllers as in the controller mode, while switched on with double taps
//   the note ends    when blowing stops, or (noteEnd) only with a suck
//   a full blow      kept for 2 seconds, if chosen (noteHold): holds the note, see notes.h.
//                    While it is held, nothing here is sent
//
// The notes are on the same MIDI channel as the controllers (midiChannel).

// Tilt A has to be this much nearer to another note than to the one sounding before that note
// takes over, in semitones: at the border between two notes it does not flutter between them.
const float notesChangeMargin = 0.3;

// 1: while a note sounds, blow is also sent as channel aftertouch.
// Default; the settings page can change it.
uint8_t notesAftertouch = 1;

// The note that is sounding. Its number and channel are kept from when it started: the settings
// may change before it ends.
bool notesOn = false;
uint8_t notesNote = 0;
uint8_t notesChannel = 1;
uint16_t notesPressureSent = CC_NOT_SENT;     // the aftertouch last sent, 0..127

// Blow as the aftertouch of the note that sounds. It goes out only when it changed.
void notesSendPressure() {
  if (!notesAftertouch) return;
  uint8_t step;
  if (!noteStepToSend(blowOut, notesPressureSent, step)) return;
  notesPressureSent = step;
  sendMidi(208 + (notesChannel - 1), step, 0);                   // channel aftertouch: one data byte
}

void notesStart(uint8_t note, uint8_t velocity) {
  bool tied = notesOn;
  notesChannel = midiChannel;
  notesNote = note;
  if (!tied) {
    // its aftertouch goes first, so that the note starts with it
    notesPressureSent = CC_NOT_SENT;
    notesSendPressure();
  }
  sendMidi(144 + (notesChannel - 1), notesNote, velocity);       // note on
  notesOn = true;
  noteSounding = notesNote;
  noteSoundingVelocity = velocity;
  if (debugSerial) {
    Serial.print("note on: ");
    Serial.println(notesNote);
  }
}

void notesStop(uint8_t velocity) {
  noteHeld = false;
  if (!notesOn) return;
  if (notesPressureSent != CC_NOT_SENT && notesPressureSent != 0) {
    notesPressureSent = 0;                                       // leave no aftertouch behind on the channel
    sendMidi(208 + (notesChannel - 1), 0, 0);
  }
  sendMidi(128 + (notesChannel - 1), notesNote, velocity);       // note off
  notesOn = false;
  noteSounding = -1;
  if (debugSerial) {
    Serial.print("note off: ");
    Serial.println(notesNote);
  }
}

// ---- the four functions of the mode (see modes.h) -------------------------------------------

void notesBreath() {
  if (noteHeldNow(notesOn)) return;
  // the controllers first: a note starts with its breath value already there, and ends after
  // the breath went to 0
  controllerBreath();
  uint8_t velocity;
  if (!notesOn) {
    if (noteStartsNow(velocity)) {
      notesStart(noteNearest(notePitchNow()), velocity);
    }
    return;
  }
  if (noteEndsNow(velocity)) {
    notesStop(velocity);
    return;
  }
  notesSendPressure();
}

void notesTilt(uint8_t which) {
  if (noteHeld) return;
  controllerTilt(which);
  if (which != 0 || !notesOn || !modeMaySend()) {
    return;
  }
  // tilt A moved to another note while blowing: play it, tied to the one before
  float pitch = notePitchNow();
  uint8_t nearest = noteNearest(pitch);
  if (nearest == notesNote || fabsf(pitch - nearest) + notesChangeMargin >= fabsf(pitch - notesNote)) {
    return;
  }
  uint8_t before = notesNote;
  uint8_t beforeChannel = notesChannel;
  notesStart(nearest, noteVelocityNow());
  sendMidi(128 + (beforeChannel - 1), before, noteReleaseVelocity);
}

void notesSilence() {
  notesStop(noteReleaseVelocity);
}

// Whoever listens now has not heard a note start: there is none to end. And every controller
// goes out again with its next reading.
void notesReset() {
  notesOn = false;
  noteSounding = -1;
  notesPressureSent = CC_NOT_SENT;
  noteForget();
  controllerReset();
}
