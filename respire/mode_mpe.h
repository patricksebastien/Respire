// Playing mode "MPE": blowing plays a note, tilt chooses, bends and shapes it.
// Included from modes.h.
//
// MPE (MIDI Polyphonic Expression) gives every note a MIDI channel of its own, so that pitch
// bend, pressure and timbre belong to that note alone. Respire plays one note at a time, on one
// such channel (mpeChannel, 2 by default: the first note channel of an MPE instrument whose
// main channel is 1).
//
//   blowing starts   note on. Which note: where tilt A is, between the lowest and the highest
//                    note, on the nearest note of the scale
//   blow             the pressure of the note (channel aftertouch), 0..127
//   tilt A           glide: pitch bend, by as many semitones as tilt A has moved along the notes
//                    since the note started. So a note starts in tune and slides from there
//   tilt B           slide: CC 74, 0..127 (a split tilt B: 64 at rest)
//   the note ends    when blowing stops. Or, if chosen (mpeNoteEnd), only with a suck: until
//                    then blowing again shapes the same note
//
// What receives this has to be set to MPE, and the pitch bend range of its notes to the same
// number of semitones as mpeBendRange. 48 is what MPE uses when nothing else was agreed.
//
// Both tilts are used whatever the tilt mode, and neither has to be set up: without positions
// for tilt A every note is the lowest note and nothing bends, and without tilt B no slide is sent.

// ---- settings: defaults here, the settings page can change them ---------------------------
uint8_t mpeChannel = 2;           // (*) MIDI channel of the note, 1..16
uint8_t mpeNoteLow = 48;          // (*) the note at the lowest position of tilt A (60 is middle C)
uint8_t mpeNoteHigh = 72;         // (*) ... and at its highest position
uint8_t mpeScale = 3;             // (*) which notes in between can start: see mpeScales
uint8_t mpeBendRange = 48;        // (*) semitones a full pitch bend is worth where the notes are played.
                                  //     0: tilt A does not bend the pitch
uint8_t mpeVelocity = 127;        // (*) velocity of every note on. How loud is up to the pressure
uint8_t mpeNoteEnd = 0;           // (*) 0: the note ends when blowing stops. 1: with a suck

// The notes of each scale, as semitones above the lowest note: '1' is in the scale.
// (A new scale goes at the end: the numbers of the others are remembered in the preferences.)
const char *const mpeScales[] = {
  "111111111111",                 // 0 every semitone
  "101011010101",                 // 1 major
  "101101011010",                 // 2 minor
  "101010010100",                 // 3 major, five notes (pentatonic)
  "100101010010",                 // 4 minor, five notes
};
const uint8_t mpeScaleCount = sizeof(mpeScales) / sizeof(mpeScales[0]);

const float mpeStartLevel = 2.0;  // of 127: a note starts when blow is at least this. (It ends at 0.)
const float mpeSuckLevel = 2.0;   // of 127: with mpeNoteEnd 1, a suck stronger than this ends the note
const uint8_t mpeReleaseVelocity = 64;  // velocity of a note off when blowing just stopped
const uint16_t mpeBendCentre = 8192;    // pitch bend runs from 0 to 16383: this is "no bend"
const uint16_t mpeBendStep = 4;   // a bend is sent again once it moved this much (2 cents at 48 semitones)
const uint8_t mpeSlideCC = 74;    // the controller MPE uses for the third dimension of a note

// ---- the note that is sounding --------------------------------------------------------------
// Its number and channel are kept from when it started: the settings may change before it ends.
bool mpeNoteOn = false;
uint8_t mpeNote = 0;
uint8_t mpeNoteChannel = 1;
float mpeNotePitch = 0;           // where tilt A was along the notes when it started, in semitones

const uint16_t MPE_NOT_SENT = 0xFFFF;
uint16_t mpePressureSent = MPE_NOT_SENT;  // 0..127
uint16_t mpeSlideSent = MPE_NOT_SENT;     // 0..127
uint16_t mpeBendSent = MPE_NOT_SENT;      // 0..16383

uint8_t mpeLowestNote() {
  return (mpeNoteLow < mpeNoteHigh) ? mpeNoteLow : mpeNoteHigh;
}

uint8_t mpeHighestNote() {
  return (mpeNoteLow < mpeNoteHigh) ? mpeNoteHigh : mpeNoteLow;
}

// Where tilt A is along the notes, in semitones (a MIDI note number, and anything in between):
// the lowest note at its lowest position, the highest at its highest.
float mpePitchNow() {
  const Tilt &tilt = tilts[0];
  if (!tilt.usable) {
    return mpeLowestNote();
  }
  float part = tilt.split ? (tilt.out + 127.0f) / 254.0f : tilt.out / 127.0f;
  if (part < 0) part = 0;
  if (part > 1) part = 1;
  return mpeLowestNote() + part * (mpeHighestNote() - mpeLowestNote());
}

// The note of the scale nearest to a pitch. The scale starts on the lowest note.
uint8_t mpeNearestNote(float pitch) {
  const char *scale = mpeScales[(mpeScale < mpeScaleCount) ? mpeScale : 0];
  uint8_t lowest = mpeLowestNote();
  uint8_t nearest = lowest;
  float nearestGap = 1000;
  for (int note = lowest; note <= mpeHighestNote(); note++) {
    if (scale[(note - lowest) % 12] != '1') continue;
    float gap = fabsf(pitch - note);
    if (gap < nearestGap) {
      nearestGap = gap;
      nearest = note;
    }
  }
  return nearest;
}

// A value of 0.0 .. 127.0 as the step to send, or false when it is not worth sending: it is the
// step last sent, or so close to it that it would flicker (see sendCCIfChanged).
bool mpeStepToSend(float value, uint16_t lastSent, uint8_t &step) {
  if (value < 0) value = 0;
  if (value > 127) value = 127;
  step = (uint8_t)(value + 0.5f);
  if (step == lastSent) return false;
  if (lastSent != MPE_NOT_SENT && step != 0 && step != 127 &&
      fabsf(value - lastSent) < 0.5f + sendHysteresis) {
    return false;
  }
  return true;
}

// The three dimensions of the sounding note. Each goes out only when it changed.
void mpeSendPressure() {
  uint8_t step;
  if (!mpeStepToSend(blowOut, mpePressureSent, step)) return;
  mpePressureSent = step;
  sendMidi(208 + (mpeNoteChannel - 1), step, 0);          // channel aftertouch: one data byte
}

void mpeSendSlide() {
  const Tilt &tilt = tilts[1];
  if (!tilt.usable) return;
  uint8_t step;
  float value = tilt.split ? (tilt.out + 127.0f) / 2.0f : tilt.out;
  if (!mpeStepToSend(value, mpeSlideSent, step)) return;
  mpeSlideSent = step;
  sendMidi(176 + (mpeNoteChannel - 1), mpeSlideCC, step);
}

void mpeSendBend() {
  if (mpeBendRange == 0) return;
  float semitones = mpePitchNow() - mpeNotePitch;
  long bend = mpeBendCentre + lroundf(semitones / mpeBendRange * 8192.0f);
  if (bend < 0) bend = 0;
  if (bend > 16383) bend = 16383;
  long moved = bend - (long)mpeBendSent;
  if (mpeBendSent != MPE_NOT_SENT && moved > -(long)mpeBendStep && moved < (long)mpeBendStep) return;
  mpeBendSent = bend;
  sendMidi(224 + (mpeNoteChannel - 1), bend & 0x7F, bend >> 7);  // low 7 bits first
}

void mpeStartNote() {
  mpeNoteChannel = mpeChannel;
  mpeNotePitch = mpePitchNow();
  mpeNote = mpeNearestNote(mpeNotePitch);

  // its bend, slide and pressure go first, so that the note starts with them
  mpeBendSent = mpeBendCentre;
  sendMidi(224 + (mpeNoteChannel - 1), mpeBendCentre & 0x7F, mpeBendCentre >> 7);
  mpeSlideSent = MPE_NOT_SENT;
  mpeSendSlide();
  mpePressureSent = MPE_NOT_SENT;
  mpeSendPressure();
  sendMidi(144 + (mpeNoteChannel - 1), mpeNote, mpeVelocity);    // note on
  mpeNoteOn = true;
  noteSounding = mpeNote;
  if (debugSerial) {
    Serial.print("note on: ");
    Serial.println(mpeNote);
  }
}

void mpeEndNote(uint8_t velocity) {
  if (!mpeNoteOn) return;
  sendMidi(128 + (mpeNoteChannel - 1), mpeNote, velocity);       // note off
  mpeNoteOn = false;
  noteSounding = -1;
  if (debugSerial) {
    Serial.print("note off: ");
    Serial.println(mpeNote);
  }
}

// ---- the four functions of the mode (see modes.h) -------------------------------------------

void mpeBreath() {
  if (!mpeNoteOn) {
    if (blowOut >= mpeStartLevel && modeMaySend()) {
      mpeStartNote();
    }
    return;
  }
  if (mpeNoteEnd == 0) {
    if (blowOut <= 0) {
      mpeEndNote(mpeReleaseVelocity);
      return;
    }
  } else if (suckOut > mpeSuckLevel) {
    mpeEndNote((uint8_t)(suckOut + 0.5f));    // the harder the suck, the faster the release
    return;
  }
  mpeSendPressure();
}

void mpeTilt(uint8_t which) {
  if (!mpeNoteOn) return;
  if (which == 0) {
    mpeSendBend();
  } else {
    mpeSendSlide();
  }
}

void mpeSilence() {
  mpeEndNote(mpeReleaseVelocity);
}

// Whoever listens now has not heard a note start: there is none to end.
void mpeReset() {
  mpeNoteOn = false;
  noteSounding = -1;
  mpePressureSent = MPE_NOT_SENT;
  mpeSlideSent = MPE_NOT_SENT;
  mpeBendSent = MPE_NOT_SENT;
}
