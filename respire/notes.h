// Choosing notes: what the playing modes that play notes have in common (mode_mpe.h,
// mode_notes.h, mode_arp.h). Included from modes.h.
//
// The notes lie along tilt A: the lowest note at its lowest position, the highest note at its
// highest, and between them the notes of a scale that starts on the lowest note. Blowing starts
// the note nearest to where tilt A is. Without positions for tilt A that is always the lowest note.
//
// The velocity of a note is how hard its blow starts. When blowing begins, the first reading is
// always a small one, whatever comes after it. So the blow is watched for a moment
// (noteAttackTime) before the note starts, and the highest value in that time is the velocity:
// a blow that starts hard has got far by then, a gentle one has not. The price is that every
// note starts that moment later. With noteVelocityFromBlow off, a note starts with the first
// reading and a fixed velocity. The velocity is never more than the blow got to: a gentle blow
// cannot give a loud note.
//
// A note ends when blowing stops. That is not "when blow is 0": the rest pressure drifts while
// playing (warmth and moisture in the tube), and once it has left the dead band, blow rests a
// little above 0 and never gets there. So a note ends under noteStopLevel, and starts at
// noteStartLevel, a bit higher, so that a breath at the border does not start and end notes.
//
// Holding a note (noteHold, off unless chosen). Blow at its highest, kept there for noteHoldTime,
// holds the note that sounds: from then on it goes on by itself, and neither breath nor tilt is
// listened to. Nothing is sent, so every controller, the aftertouch and the pitch stay where
// they were, and you can stop blowing. Doing the same again lets the note go: breath and tilt
// are listened to again, and the note ends when blowing stops, as always. Between the two the
// blow has to let go, back to (nearly) nothing: one long full blow holds, it does not also let
// go 2 seconds later. Pausing ends a held note like any other.

// ---- settings: defaults here, the settings page can change them ---------------------------
uint8_t noteLow = 48;             // (*) the note at the lowest position of tilt A (60 is middle C)
uint8_t noteHigh = 72;            // (*) ... and at its highest position
uint8_t noteScale = 3;            // (*) which notes in between can be played: see noteScales
uint8_t noteVelocityFromBlow = 1; // (*) 1: the velocity of a note is how hard its blow starts. 0: always noteVelocity
uint8_t noteAttackTime = 20;      // (*) ms the start of a blow is watched for its velocity. The note starts after it
uint8_t noteVelocity = 127;       // (*) the velocity of every note while it does not follow the blow
uint8_t noteEnd = 0;              // (*) 0: a note ends when blowing stops. 1: with a suck
uint8_t noteHold = 0;             // (*) 1: a full blow kept for noteHoldTime holds the note, and lets it go again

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

const float noteStartLevel = 2.0; // of 127: a note starts when blow is at least this,
const float noteStopLevel = 1.0;  // ... and ends when blow is back under this (see above)
const float noteSuckLevel = 2.0;  // of 127: with noteEnd 1, a suck stronger than this ends the note
const uint8_t noteReleaseVelocity = 64;   // velocity of a note off when blowing just stopped

const float noteHoldLevel = 125.0;        // of 127: blow at least this is "at its highest". (Not 127 itself:
                                          // the smoothed value takes a while to get all the way there)
const float noteHoldLetGo = 5.0;          // of 127: blow under this has let go
const unsigned long noteHoldTime = 2000;  // ms blow has to stay at its highest

// The MIDI note that is sounding right now, for the settings page. -1: none
int16_t noteSounding = -1;
uint8_t noteSoundingVelocity = 0; // ... and the velocity it started with

// The start of a blow being watched for its velocity
bool noteAttack = false;
unsigned long noteAttackSince = 0;            // millis() when it began
float noteAttackPeak = 0;                     // the highest blow value since, 0..127

// Holding a note
bool noteHeld = false;                        // the note is held: breath and tilt are not listened to
bool noteHoldReady = true;                    // blow has let go since the hold last changed
bool noteHoldCounting = false;                // blow is at its highest ...
unsigned long noteHoldSince = 0;              // ... since this millis()

// A blow value (0.0 .. 127.0) as a velocity. Never 0: a note on with velocity 0 is a note off.
uint8_t noteVelocityOf(float blow) {
  if (blow < 1) return 1;
  if (blow > 127) return 127;
  return (uint8_t)(blow + 0.5f);
}

// The velocity for a note that starts in the middle of a blow (see mode_notes.h): how hard the
// blow is right now
uint8_t noteVelocityNow() {
  return noteVelocityFromBlow ? noteVelocityOf(blowOut) : noteVelocity;
}

// Forget a blow that was being watched, and that a note was held. For a mode's reset().
void noteForget() {
  noteAttack = false;
  noteHeld = false;
  noteHoldCounting = false;
}

// Was blow just kept at its highest for noteHoldTime? Says yes once for each such blow: the
// next one only counts after the blow has let go.
bool noteHoldAsked() {
  if (blowOut < noteHoldLetGo) {
    noteHoldReady = true;
  }
  if (!noteHoldReady || blowOut < noteHoldLevel) {
    noteHoldCounting = false;
    return false;
  }
  if (!noteHoldCounting) {
    noteHoldCounting = true;
    noteHoldSince = millis();
    return false;
  }
  if (millis() - noteHoldSince < noteHoldTime) {
    return false;
  }
  noteHoldCounting = false;
  noteHoldReady = false;
  return true;
}

// Is the note held? A mode that plays notes calls this first with every breath reading, saying
// whether a note of its own is sounding, and while the answer is yes does nothing with the
// reading. Its tilt() looks at noteHeld and does nothing either. (A mode that ends its note
// for another reason sets noteHeld to false itself.)
bool noteHeldNow(bool sounding) {
  if (!noteHold || !sounding) {
    noteHeld = false;
  }
  if (!noteHold) {
    noteHoldCounting = false;
    return false;
  }
  if (noteHoldAsked()) {
    noteHeld = sounding && !noteHeld;         // hold the note that sounds, or let the held one go
  }
  return noteHeld;
}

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

// The note that is some notes of the scale above another: from has to be a note of the scale,
// and steps says how many notes up (0: from itself). It stops at the last one MIDI has.
uint8_t noteScaleUp(uint8_t from, uint8_t steps) {
  const char *scale = noteScales[(noteScale < noteScaleCount) ? noteScale : 0];
  uint8_t lowest = noteLowest();
  uint8_t found = from;
  for (int note = from + 1; note <= 127 && steps > 0; note++) {
    if (note < lowest || scale[(note - lowest) % 12] != '1') continue;
    found = note;
    steps--;
  }
  return found;
}

// A value of 0.0 .. 127.0 as the step to send (for aftertouch, say), or false when it is not
// worth sending: it is the step last sent, or so close to it that it would flicker (see
// sendCCIfChanged in respire_util.h). lastSent is CC_NOT_SENT when nothing was sent yet.
bool noteStepToSend(float value, uint16_t lastSent, uint8_t &step) {
  if (value < 0) value = 0;
  if (value > 127) value = 127;
  step = (uint8_t)(value + 0.5f);
  if (step == lastSent) return false;
  if (lastSent != CC_NOT_SENT && step != 0 && step != 127 &&
      fabsf(value - lastSent) < 0.5f + sendHysteresis) {
    return false;
  }
  return true;
}

// Is the breath starting a note? Call with every breath reading while no note sounds. When it
// says yes, velocity is the one for the note on. (Nothing starts while nothing may be sent: see
// modeMaySend.)
bool noteStartsNow(uint8_t &velocity) {
  if (blowOut < noteStartLevel || !modeMaySend()) {
    noteAttack = false;                       // a puff that was over before its note started
    return false;
  }
  if (!noteVelocityFromBlow) {
    velocity = noteVelocity;
    return true;
  }
  if (!noteAttack) {
    noteAttack = true;
    noteAttackSince = millis();
    noteAttackPeak = 0;
  }
  if (blowOut > noteAttackPeak) {
    noteAttackPeak = blowOut;
  }
  if (millis() - noteAttackSince < noteAttackTime) {
    return false;                             // still watching
  }
  noteAttack = false;
  velocity = noteVelocityOf(noteAttackPeak);
  return true;
}

// Is the breath ending the note that sounds? If so, velocity is the one for its note off.
bool noteEndsNow(uint8_t &velocity) {
  if (noteEnd == 0) {
    velocity = noteReleaseVelocity;
    return blowOut < noteStopLevel;
  }
  velocity = (uint8_t)(suckOut + 0.5f);       // the harder the suck, the faster the release
  return suckOut > noteSuckLevel;
}
