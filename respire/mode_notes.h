// Playing mode "MIDI notes": everything the controller mode sends, plus notes.
// For any instrument that plays MIDI notes; it does not have to know MPE. Included from modes.h.
//
//   blowing starts   note on. Which note: where tilt A is along the notes (see notes.h)
//   blow, suck       their controllers, exactly as in the controller mode (mode_controller.h).
//                    The blow controller is CC 2, breath, unless it was changed: what wind sounds
//                    listen to for how loud they are
//   tilt A           moving it to another note while blowing plays that note, tied to the one
//                    before: the new note starts before the old one ends
//   tilt A, tilt B   their controllers as in the controller mode, while switched on with double taps
//   the note ends    when blowing stops, or (noteEnd) only with a suck
//
// The notes are on the same MIDI channel as the controllers (midiChannel).

// Tilt A has to be this much nearer to another note than to the one sounding before that note
// takes over, in semitones: at the border between two notes it does not flutter between them.
const float notesChangeMargin = 0.3;

// The note that is sounding. Its number and channel are kept from when it started: the settings
// may change before it ends.
bool notesOn = false;
uint8_t notesNote = 0;
uint8_t notesChannel = 1;

void notesStart(uint8_t note) {
  notesChannel = midiChannel;
  notesNote = note;
  sendMidi(144 + (notesChannel - 1), notesNote, noteVelocity);   // note on
  notesOn = true;
  noteSounding = notesNote;
  if (debugSerial) {
    Serial.print("note on: ");
    Serial.println(notesNote);
  }
}

void notesStop(uint8_t velocity) {
  if (!notesOn) return;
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
  // the controllers first: a note starts with its breath value already there, and ends after
  // the breath went to 0
  controllerBreath();
  if (!notesOn) {
    if (noteStartsNow()) {
      notesStart(noteNearest(notePitchNow()));
    }
    return;
  }
  uint8_t velocity;
  if (noteEndsNow(velocity)) {
    notesStop(velocity);
  }
}

void notesTilt(uint8_t which) {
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
  notesStart(nearest);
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
  controllerReset();
}
