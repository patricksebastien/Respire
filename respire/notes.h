// Choosing notes: what the playing modes that play notes have in common (mode_mpe.h,
// mode_notes.h). Included from modes.h.
//
// The notes lie along tilt A: the lowest note at its lowest position, the highest note at its
// highest, and between them the notes of a scale that starts on the lowest note. Blowing starts
// the note nearest to where tilt A is. Without positions for tilt A that is always the lowest note.

// ---- settings: defaults here, the settings page can change them ---------------------------
uint8_t noteLow = 48;             // (*) the note at the lowest position of tilt A (60 is middle C)
uint8_t noteHigh = 72;            // (*) ... and at its highest position
uint8_t noteScale = 3;            // (*) which notes in between can be played: see noteScales
uint8_t noteVelocity = 127;       // (*) velocity of every note on. How loud is up to the breath
uint8_t noteEnd = 0;              // (*) 0: a note ends when blowing stops. 1: with a suck

// The notes of each scale, as semitones above the lowest note: '1' is in the scale.
// (A new scale goes at the end: the numbers of the others are remembered in the preferences.)
const char *const noteScales[] = {
  "111111111111",                 // 0 every semitone
  "101011010101",                 // 1 major
  "101101011010",                 // 2 minor
  "101010010100",                 // 3 major, five notes (pentatonic)
  "100101010010",                 // 4 minor, five notes
};
const uint8_t noteScaleCount = sizeof(noteScales) / sizeof(noteScales[0]);

const float noteStartLevel = 2.0; // of 127: a note starts when blow is at least this. (It ends at 0.)
const float noteSuckLevel = 2.0;  // of 127: with noteEnd 1, a suck stronger than this ends the note
const uint8_t noteReleaseVelocity = 64;   // velocity of a note off when blowing just stopped

// The MIDI note that is sounding right now, for the settings page. -1: none
int16_t noteSounding = -1;

uint8_t noteLowest() {
  return (noteLow < noteHigh) ? noteLow : noteHigh;
}

uint8_t noteHighest() {
  return (noteLow < noteHigh) ? noteHigh : noteLow;
}

// Where tilt A is along the notes, in semitones (a MIDI note number, and anything in between)
float notePitchNow() {
  const Tilt &tilt = tilts[0];
  if (!tilt.usable) {
    return noteLowest();
  }
  // a split tilt runs from -127 to 127, with its rest position in the middle of the notes
  float part = tilt.split ? (tilt.out + 127.0f) / 254.0f : tilt.out / 127.0f;
  if (part < 0) part = 0;
  if (part > 1) part = 1;
  return noteLowest() + part * (noteHighest() - noteLowest());
}

// The note of the scale nearest to a pitch
uint8_t noteNearest(float pitch) {
  const char *scale = noteScales[(noteScale < noteScaleCount) ? noteScale : 0];
  uint8_t lowest = noteLowest();
  uint8_t nearest = lowest;
  float nearestGap = 1000;
  for (int note = lowest; note <= noteHighest(); note++) {
    if (scale[(note - lowest) % 12] != '1') continue;
    float gap = fabsf(pitch - note);
    if (gap < nearestGap) {
      nearestGap = gap;
      nearest = note;
    }
  }
  return nearest;
}

// Is the breath starting a note? (Only while something may be sent: see modeMaySend.)
bool noteStartsNow() {
  return blowOut >= noteStartLevel && modeMaySend();
}

// Is the breath ending the note that sounds? If so, velocity is the one for its note off.
bool noteEndsNow(uint8_t &velocity) {
  if (noteEnd == 0) {
    velocity = noteReleaseVelocity;
    return blowOut <= 0;
  }
  velocity = (uint8_t)(suckOut + 0.5f);       // the harder the suck, the faster the release
  return suckOut > noteSuckLevel;
}
