// Small helpers shared by accel.h, blowsuck.h and modes.h: the smoothing filter, scaling to the
// MIDI range, the response curve, and sending one MIDI control change.
// Included from respire.ino after the globals it uses (oscUdp, bridgeFound, sendSensorData,
// sendHysteresis, useFineSteps).

#ifndef RESPIRE_UTIL_H
#define RESPIRE_UTIL_H

const uint16_t CC_NOT_SENT = 0xFFFF;  // "nothing sent yet" marker, so the next value always goes out

// speed counters, turned into per-second rates once a second (see updateTiming() in respire.ino)
unsigned long timingLoops = 0;
unsigned long timingReadings = 0;
unsigned long timingMessages = 0;
unsigned long timingErrors = 0;
float rateLoops = 0;
float rateReadings = 0;
float rateMessages = 0;
float rateErrors = 0;

// true while the visualizer app (tools/visualizer) is asking for live data, see visualizer.h
bool vizActive = false;

// true while the settings page (web.h) is open in a browser: it shows live values too
volatile bool webWatching = false;

// The sensors only measure. What is made of a new reading is up to the playing mode: these are
// in modes.h, further down in the sketch, and the sensors call them when they have one.
void modeBreath();                // blowOut, suckOut and breathState are new
void modeTilt(uint8_t which);     // tilts[which].out is new: 0 is tilt A, 1 is tilt B
bool modeNeedsTilt();             // the mode uses a tilt whatever the tilt mode
bool modeFollowsTiltMode();       // the mode sends the tilts that the tilt mode switches on

// Smoothing with the "One Euro" filter (Casiez, Roussel, Vogel, 2012), made for noisy live input.
// It is a low-pass filter whose strength follows how fast the value is moving:
//   value held steady  -> strong smoothing, the noise is removed
//   value moving fast  -> almost no smoothing, so an attack is not delayed
// minCutoff (Hz): smoothing while steady. Lower = steadier, but slow small changes follow later.
// beta: how quickly the smoothing lets go when the value moves. Higher = faster, but less steady.
const float filterSpeedCutoff = 5.0;    // Hz, smoothing of the speed estimate itself

struct Smoother {
  float value;      // smoothed value
  float speed;      // smoothed rate of change, in units per second
  bool primed;

  Smoother() : value(0), speed(0), primed(false) {}

  // weight of a new sample for a low-pass filter with this cutoff, dt in seconds
  static float weight(float cutoffHz, float dt) {
    float tau = 1.0f / (6.2831853f * cutoffHz);
    return 1.0f / (1.0f + tau / dt);
  }

  // dtMs = time since the previous call, in milliseconds
  float update(float input, float dtMs, float minCutoff, float beta) {
    if (!primed) {
      value = input;                    // the first value passes straight through
      speed = 0;
      primed = true;
      return value;
    }
    if (dtMs <= 0) {
      return value;
    }
    float dt = dtMs / 1000.0f;
    speed += weight(filterSpeedCutoff, dt) * ((input - value) / dt - speed);
    float cutoff = minCutoff + beta * fabsf(speed);
    value += weight(cutoff, dt) * (input - value);
    return value;
  }

  void reset() {
    primed = false;
  }
};

// Scale a reading to the MIDI range. Returns 0.0 .. 127.0, clamped.
// inMin maps to 0 and inMax to 127; inMin may be greater than inMax.
float scaleToMidi(float x, float inMin, float inMax) {
  if (inMax == inMin) return 0.0f;    // no range at all (both ends set to the same value in the settings page)
  float v = (x - inMin) * 127.0f / (inMax - inMin);
  if (v < 0.0f) v = 0.0f;
  if (v > 127.0f) v = 127.0f;
  return v;
}

// Response curve: bends a value between 0 and 1 without moving its two ends.
// curve is -1 .. 1, and 0 is a straight line. Above 0 the value rises fast at first and slowly
// towards the top, so high values are reached sooner. Below 0 it is the other way round: a
// soft start, and the top only comes at the very end. The steepest part is about curveStrength
// times as steep as the straight line at most, so noise is never blown up by more than that.
const float curveStrength = 5.0;

float applyCurve(float x, float curve) {
  float k = curveStrength * curve;
  if (fabsf(k) < 0.01f) return x;
  return (1.0f - expf(-k * x)) / (1.0f - expf(-k));
}

// The same for a value of 0.0 .. 127.0
float curveMidi(float value, float curve) {
  return 127.0f * applyCurve(value / 127.0f, curve);
}

// Send one MIDI message to TouchOSC Bridge. status says what it is and on which channel: for
// channel 1, 176 is a control change, 144 a note on, 128 a note off, 208 channel aftertouch
// and 224 a pitch bend; add 1 for channel 2, and so on. data1 and data2 are its two data bytes
// (0..127): CC number and value, note and velocity, or the low and high 7 bits of a pitch bend.
// TouchOSC wants the four bytes in this order: [0, data2, data1, status].
void sendMidi(uint8_t status, uint8_t data1, uint8_t data2) {
  uint8_t midi[4];
  midi[0] = 0;
  midi[1] = data2;
  midi[2] = data1;
  midi[3] = status;
  oscUdp.sendMessage("/midi", "m", midi);
  timingMessages++;
}

// MIDI channel of the controllers, 1 to 16. Default; the settings page can change it (see README).
uint8_t midiChannel = 1;

// Send one MIDI control change
void sendCC(uint8_t cc, uint8_t value) {
  sendMidi(176 + (midiChannel - 1), cc, value);
}

// MIDI learn. A program that is learning a controller takes the first one it hears, or the
// last. So that it hears the right one, the settings page can have one controller sent alone
// (see web.h): a sweep from 0 to 127 and back, made up here, with nobody blowing or tilting.
// Only the plain 128 steps are used, never the fine part on CC number + 32, which the program
// might learn instead. While the sweep runs nothing else is sent.
const uint8_t learnSteps = 16;                // steps on the way up, and as many on the way down
const unsigned long learnPeriod = 15;         // milliseconds between two of them: half a second in all
bool learnRunning = false;
uint8_t learnCC = 0;                          // the controller being swept
uint8_t learnStepNow = 0;                     // 0 .. 2 * learnSteps
unsigned long learnLast = 0;                  // millis() of the last step

void learnStart(uint8_t cc) {
  learnCC = cc;
  learnStepNow = 0;
  learnLast = millis() - learnPeriod;         // the first step goes out at once
  learnRunning = true;
}

// Call on every pass of loop(): sends the next step of the sweep when it is due.
void learnStep() {
  if (!learnRunning || millis() - learnLast < learnPeriod) return;
  learnLast = millis();
  uint8_t height = (learnStepNow <= learnSteps) ? learnStepNow : 2 * learnSteps - learnStepNow;
  sendCC(learnCC, (127 * height + learnSteps / 2) / learnSteps);
  if (learnStepNow == 2 * learnSteps) {
    learnRunning = false;
  } else {
    learnStepNow++;
  }
}

// Fine steps (useFineSteps): a value is sent in 16384 steps instead of 128, as a "14 bit"
// controller. MIDI has these for CC 0 to 31 only: the coarse part (0..127) goes on the CC
// number itself and the fine part (0..127) on that number + 32. A CC number from 32 up keeps
// its 128 steps.
const uint16_t fineTop = 16383;
const float finePerStep = 129.0;    // 16383 / 127: fine steps in one ordinary step
const float fineHysteresis = 2.0;   // like sendHysteresis, in fine steps: keeps the noise of a held value from being sent

bool sentFine(uint8_t cc) {
  return useFineSteps && cc < 32;
}

// What was last sent on a controller, as 0.0 .. 127.0 whatever its steps. NAN: nothing yet.
float sentAsMidi(uint8_t cc, uint16_t lastSent) {
  if (lastSent == CC_NOT_SENT) return NAN;
  return sentFine(cc) ? lastSent / finePerStep : lastSent;
}

// Send a control change only when there is somewhere to send it, sending is on and the value
// changed. value is 0.0 .. 127.0 and is rounded to a step. lastSent is in steps: 0..127, or
// 0..16383 with fine steps. Returns true when something went out.
bool sendCCIfChanged(uint8_t cc, float value, uint16_t &lastSent) {
  if (!bridgeFound) return false;             // TouchOSC Bridge has not been found yet
  if (!sendSensorData) return false;          // paused by a single tap
  if (learnRunning) return false;             // one controller is being sent alone
  bool fine = sentFine(cc);
  float steps = fine ? value * finePerStep : value;
  uint16_t top = fine ? fineTop : 127;
  uint16_t rounded = (uint16_t)(steps + 0.5f);
  if (rounded > top) rounded = top;
  if (rounded == lastSent) return false;
  // hysteresis: a value sitting between two steps must not flicker between them.
  // It adds no delay. The two ends (0 and the top) are always reached.
  if (lastSent != CC_NOT_SENT && rounded != 0 && rounded != top &&
      fabsf(steps - lastSent) < 0.5f + (fine ? fineHysteresis : sendHysteresis)) {
    return false;
  }
  if (fine) {
    // coarse part first, and only when it changed: a receiver takes the fine part as 0 when a
    // coarse part arrives, and waits for the fine part that follows
    if (lastSent == CC_NOT_SENT || (rounded >> 7) != (lastSent >> 7)) {
      sendCC(cc, rounded >> 7);
    }
    sendCC(cc + 32, rounded & 0x7F);
  } else {
    sendCC(cc, rounded);
  }
  lastSent = rounded;
  return true;
}

#endif
