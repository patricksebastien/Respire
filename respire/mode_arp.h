// Playing mode "arpeggio": while you blow, the notes of a chord are played one after the other,
// in time. For any instrument that plays MIDI notes. Included from modes.h.
//
//   blowing starts   the arpeggio starts, with its first note
//   tilt A           the note the chord is built on, along the notes (see notes.h). Moving it
//                    while the arpeggio runs moves the chord, from the next note on
//   blow             the velocity of each note is how hard you are blowing when it starts
//   blow, suck       their controllers as in the controller mode, and blow as aftertouch as in
//                    the MIDI notes mode (mode_controller.h, mode_notes.h)
//   tilt A, tilt B   their controllers as in the controller mode, while switched on with double taps
//   blowing stops    the arpeggio stops. Or (noteEnd) it keeps running until a suck, at the
//                    velocity of the last note that was blown
//
// The chord is made of notes of the scale: from the note tilt A chooses, every arpStep-th note
// of the scale upwards, arpNotes of them. With a seven note scale and a step of 2 that is a
// triad, and which triad follows the scale: major on its first note, minor on its second.
//
// The tempo is Respire's own: arpBpm beats a minute, arpRate notes to the beat. Nothing keeps
// it in step with another clock.
//
// The notes are on the MIDI channel of the controllers (midiChannel).

// ---- settings: defaults here, the settings page can change them ---------------------------
float arpBpm = 120;               // (*) tempo, in beats a minute
uint8_t arpRate = 2;              // (*) notes to the beat: 1 to 4
uint8_t arpPattern = 0;           // (*) the order of the notes: 0 up, 1 down, 2 up and down, 3 any
uint8_t arpNotes = 3;             // (*) how many notes the chord has: 1 to 8
uint8_t arpStep = 2;              // (*) notes of the scale from one note of the chord to the next: 1 to 7
uint8_t arpGate = 80;             // (*) how long a note sounds, in percent of the time to the next one.
                                  //     100: until the next one starts

const float arpBpmLowest = 20;    // the tempo stays between these, whatever the setting says
const float arpBpmHighest = 300;

// ---- the arpeggio that is running -------------------------------------------------------------
bool arpRunning = false;
unsigned long arpStepAt = 0;      // micros() at which the note of this step was due
uint16_t arpPosition = 0;         // how many notes were played since it started
uint8_t arpRoot = 0;              // the note the chord is built on
uint8_t arpVelocity = 100;        // of the last note that was blown
uint32_t arpDice = 2463534242UL;  // for the pattern "any"

// The note that is sounding. Its number and channel are kept from when it started: the settings
// may change before it ends.
bool arpNoteOn = false;
uint8_t arpNote = 0;
uint8_t arpChannel = 1;
uint16_t arpPressureSent = CC_NOT_SENT;       // the aftertouch last sent, 0..127

// The time from one note to the next, in microseconds
unsigned long arpPeriod() {
  float bpm = arpBpm;
  if (!(bpm >= arpBpmLowest)) bpm = arpBpmLowest;       // (also when it is not a number)
  if (bpm > arpBpmHighest) bpm = arpBpmHighest;
  uint8_t rate = (arpRate < 1) ? 1 : (arpRate > 4) ? 4 : arpRate;
  return (unsigned long)(60000000.0f / bpm / rate);
}

// Which note of the chord (0 is the one it is built on) is played at a position
uint8_t arpChordNote(uint16_t position) {
  uint8_t count = (arpNotes < 1) ? 1 : arpNotes;
  if (count == 1) return 0;
  switch (arpPattern) {
    case 1:                       // down
      return count - 1 - position % count;
    case 2: {                     // up and down: the two ends are played once
      uint8_t there = position % (2 * count - 2);
      return (there < count) ? there : 2 * count - 2 - there;
    }
    case 3:                       // any (xorshift: the same every time, which is as good)
      arpDice ^= arpDice << 13;
      arpDice ^= arpDice >> 17;
      arpDice ^= arpDice << 5;
      return arpDice % count;
    default:                      // up
      return position % count;
  }
}

// Blow as aftertouch, as in the MIDI notes mode and with its setting (notesAftertouch)
void arpSendPressure() {
  if (!notesAftertouch) return;
  uint8_t step;
  if (!noteStepToSend(blowOut, arpPressureSent, step)) return;
  arpPressureSent = step;
  sendMidi(208 + (arpChannel - 1), step, 0);
}

void arpNoteOff(uint8_t velocity) {
  if (!arpNoteOn) return;
  sendMidi(128 + (arpChannel - 1), arpNote, velocity);
  arpNoteOn = false;
  noteSounding = -1;
}

// Play the next note of the arpeggio
void arpPlay(uint8_t velocity) {
  arpNoteOff(noteReleaseVelocity);
  // the chord follows tilt A. As in the MIDI notes mode, tilt A has to be clearly nearer to
  // another note before the chord moves there. (A held arpeggio stays on its chord.)
  float pitch = notePitchNow();
  uint8_t nearest = noteNearest(pitch);
  if (!noteHeld && nearest != arpRoot && fabsf(pitch - nearest) + notesChangeMargin < fabsf(pitch - arpRoot)) {
    arpRoot = nearest;
  }
  uint8_t step = (arpStep < 1) ? 1 : arpStep;
  arpNote = noteScaleUp(arpRoot, arpChordNote(arpPosition++) * step);
  sendMidi(144 + (arpChannel - 1), arpNote, velocity);
  arpNoteOn = true;
  noteSounding = arpNote;
  noteSoundingVelocity = velocity;
}

void arpStart(uint8_t velocity) {
  arpRunning = true;
  arpChannel = midiChannel;
  arpStepAt = micros();
  arpPosition = 0;
  arpRoot = noteNearest(notePitchNow());
  arpVelocity = velocity;
  arpPressureSent = CC_NOT_SENT;
  arpSendPressure();              // first, so that the first note starts with it
  arpPlay(velocity);
  if (debugSerial) {
    Serial.print("arpeggio on: ");
    Serial.println(arpRoot);
  }
}

void arpStop(uint8_t velocity) {
  noteHeld = false;
  if (!arpRunning) return;
  if (arpPressureSent != CC_NOT_SENT && arpPressureSent != 0) {
    arpPressureSent = 0;                      // leave no aftertouch behind on the channel
    sendMidi(208 + (arpChannel - 1), 0, 0);
  }
  arpNoteOff(velocity);
  arpRunning = false;
  if (debugSerial) {
    Serial.println("arpeggio off");
  }
}

// ---- the functions of the mode (see modes.h) --------------------------------------------------

void arpBreath() {
  if (noteHeldNow(arpRunning)) return;        // held (see notes.h): it runs on by itself, in arpTick()
  controllerBreath();
  uint8_t velocity;
  if (!arpRunning) {
    if (noteStartsNow(velocity)) {
      arpStart(velocity);
    }
    return;
  }
  if (noteEndsNow(velocity)) {
    arpStop(velocity);
    return;
  }
  arpSendPressure();
}

void arpTilt(uint8_t which) {
  if (noteHeld) return;
  controllerTilt(which);          // where tilt A is counts when the next note starts
}

// Every pass of loop(): end the note that has sounded long enough, start the next when it is due
void arpTick() {
  if (!arpRunning) return;
  unsigned long period = arpPeriod();
  unsigned long since = micros() - arpStepAt;
  if (arpNoteOn && arpGate < 100 && since >= period / 100 * arpGate) {
    arpNoteOff(noteReleaseVelocity);
  }
  if (since < period) return;
  // the next note was due one period after this one, not "now": that keeps the tempo exact.
  // Unless that is long gone (the tempo was just raised, loop() was held up): then start
  // counting from here, and do not play the notes that were missed
  arpStepAt += period;
  if (micros() - arpStepAt >= period) {
    arpStepAt = micros();
  }
  if (!noteHeld && blowOut >= noteStopLevel) {  // (not > 0: see noteStopLevel)
    arpVelocity = noteVelocityNow();          // not blowing (it runs until a suck), or held: as the last one
  }
  arpPlay(arpVelocity);
}

void arpSilence() {
  arpStop(noteReleaseVelocity);
}

// Whoever listens now has not heard a note start: there is none to end. And every controller
// goes out again with its next reading.
void arpReset() {
  arpRunning = false;
  arpNoteOn = false;
  noteSounding = -1;
  arpPressureSent = CC_NOT_SENT;
  noteForget();
  controllerReset();
}
