// Tilt and tap gestures: ADXL345 accelerometer (I2C)
//
// readAccelerometer() is called from loop() every accelPeriod milliseconds. It sends the two
// tilts, and acts on taps:
//   double tap   next tilt mode (off, A, B, A and B), and sending is switched back on
//   single tap   pause / resume sending
//
// A tilt is a movement between two positions that the player chooses in the settings page
// ("Use where it is now"). While the device is still, the accelerometer measures gravity: a
// direction, which changes as the device is turned. Both positions are kept as that direction
// (x, y and z), and the value sent is how far the device has turned from the first towards the
// second, as an angle. So the two positions give exactly 0 and 127, every degree in between
// counts the same, and it does not matter how the sensor is mounted.
//
// There are two tilts, A and B, because that is all gravity can tell: a device can be tipped
// two ways (say forward / back and left / right). Turning it around the vertical, like a
// compass needle, changes nothing in what the accelerometer measures.
//
// A tilt can also be split in two, the way breath is split in blow and suck: it then has a rest
// position somewhere between its two positions, where nothing is sent, and two controllers.
// One rises from 0 to 127 from rest towards the second position (the "high side"), the other
// from rest towards the first (the "low side").

#include <ADXL345.h>                // "Accelerometer ADXL345" by Seeed Studio
ADXL345 adxl;

#define ADXL345_I2C_ADDR 0x53       // the address the ADXL345 library uses

// Tilt mode after power-up (see tiltMode): 0 off, 1 A, 2 B, 3 A and B.
// Default; the settings page can change it.
uint8_t tiltModeAtStart = 0;

// A stored position is a real one when it measures about 1 g. Less than this: not set.
const float tiltPositionSet = 0.5;            // g
// The two positions of a tilt have to be further apart than tiltArcMin. And less than
// tiltArcMax: close to half a turn they are opposite each other, and there is no telling which
// way round the movement between them goes.
const float tiltArcMin = 10 * DEG_TO_RAD;
const float tiltArcMax = 170 * DEG_TO_RAD;
// While gravity points almost along the axis a tilt turns around, that tilt cannot be told.
// Its value is held until at least this much of gravity is across the axis again.
const float tiltAcrossMin = 0.2;              // g
// A split tilt: nothing is sent within this many degrees of the rest position, on each side.
// Default; the settings page can change it.
float tiltRestBand = 3.0;
// ... and its rest position stays this far from both ends, as a part of the whole movement,
// so that each side keeps some room.
const float tiltRestEdge = 0.1;

float dot3(const float a[3], const float b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

bool tiltPositionIsSet(const float position[3]) {
  return dot3(position, position) >= tiltPositionSet * tiltPositionSet;
}

struct Tilt {
  // settings: defaults here, the settings page can change them
  uint8_t cc;               // MIDI CC number. Of a split tilt: the one of its high side
  uint8_t ccLow;            // of a split tilt: the CC number of its low side
  bool split;               // two controllers, each from the rest position outwards
  float curve;              // response curve, -1 .. 1 (see applyCurve in respire_util.h)
  float from[3];            // gravity (x, y, z in g) with the device at the position that gives 0
  float to[3];              // ... and at the one that gives 127. All zero: not set yet
  float rest[3];            // ... and at rest, for a split tilt. All zero: half way between the two

  // worked out from the positions by prepare()
  bool usable;              // from and to are set, and neither too close together nor opposite
  float arc;                // the angle between them, in radians. 0 while one is not set
  float restAt;             // where rest is on the way from "from" to "to", in radians
  float along[3];           // the direction of "from", length 1
  float across[3];          // square to it, on the side of "to", length 1

  // latest values
  float out;                // after smoothing, kept for the visualizer and the settings page: 0..127.
                            // Of a split tilt -127..127: below 0 is the low side, above 0 the high side
  uint16_t lastSent;        // in steps, see sendCCIfChanged
  uint16_t lastSentLow;     // the low side of a split tilt
  Smoother smooth;

  Tilt(uint8_t ccNumber, uint8_t ccLowNumber)
      : cc(ccNumber), ccLow(ccLowNumber), split(false), curve(0), from{0, 0, 0}, to{0, 0, 0},
        rest{0, 0, 0}, usable(false), arc(0), restAt(0), along{0, 0, 0}, across{0, 0, 0}, out(0),
        lastSent(CC_NOT_SENT), lastSentLow(CC_NOT_SENT) {}

  // Work out the movement from its two positions. Call after one of them changed.
  void prepare() {
    usable = false;
    arc = 0;
    if (tiltPositionIsSet(from) && tiltPositionIsSet(to)) {
      float fromLength = sqrtf(dot3(from, from));
      float toLength = sqrtf(dot3(to, to));
      float toUnit[3];
      for (uint8_t i = 0; i < 3; i++) {
        along[i] = from[i] / fromLength;
        toUnit[i] = to[i] / toLength;
      }
      float cosine = dot3(along, toUnit);
      if (cosine > 1.0f) cosine = 1.0f;       // rounding can take it just past the ends
      if (cosine < -1.0f) cosine = -1.0f;
      arc = acosf(cosine);
      if (arc >= tiltArcMin && arc <= tiltArcMax) {
        float sine = sinf(arc);
        for (uint8_t i = 0; i < 3; i++) {
          across[i] = (toUnit[i] - along[i] * cosine) / sine;
        }
        usable = true;

        // the rest position: half way, unless one was taken. It may have been taken a little
        // beside the movement: what counts is how far along it is
        restAt = arc / 2;
        float turned;
        if (tiltPositionIsSet(rest) && turnedBy(rest, turned)) {
          restAt = turned;
        }
        if (restAt < tiltRestEdge * arc) restAt = tiltRestEdge * arc;
        if (restAt > (1 - tiltRestEdge) * arc) restAt = (1 - tiltRestEdge) * arc;
      }
    }
    if (!usable) {
      out = 0;
    }
  }

  // How far the device has turned on the way from "from" to "to", in radians: 0 .. arc. Before
  // "from" it stays at 0 and past "to" at arc; the jump from one to the other is as far from
  // both as it can be, opposite the middle of the movement. g is the acceleration, in g.
  // Returns false while there is nothing to tell: see tiltAcrossMin.
  bool turnedBy(const float g[3], float &turned) const {
    float x = dot3(g, along);
    float y = dot3(g, across);
    if (x * x + y * y < tiltAcrossMin * tiltAcrossMin) return false;
    float angle = atan2f(y, x) - arc / 2;     // counted from the middle of the movement
    if (angle < -PI) {
      angle += TWO_PI;
    }
    turned = angle + arc / 2;
    if (turned < 0) turned = 0;
    if (turned > arc) turned = arc;
    return true;
  }

  // The value for where the device is now: 0.0 at "from" .. 127.0 at "to". Of a split tilt:
  // 0 around the rest position, up to 127.0 at "to" and down to -127.0 at "from".
  // g is the acceleration now, in g.
  // Returns false while there is nothing to tell: the tilt is not usable, or see tiltAcrossMin.
  bool position(const float g[3], float &value) const {
    float turned;
    if (!usable || !turnedBy(g, turned)) return false;
    // (each division below gives exactly 1 at the end of its way, so the ends are exactly 127)
    if (!split) {
      value = 127.0f * applyCurve(turned / arc, curve);
      return true;
    }
    // the dead band never takes more than half of the shorter side
    float band = tiltRestBand * DEG_TO_RAD;
    float shorter = (restAt < arc - restAt) ? restAt : arc - restAt;
    if (band > shorter / 2) band = shorter / 2;
    float highFrom = restAt + band;           // where the high side starts
    float lowFrom = restAt - band;            // ... and the low side
    if (turned > highFrom) {
      value = 127.0f * applyCurve((turned - highFrom) / (arc - highFrom), curve);
    } else if (turned < lowFrom) {
      value = -127.0f * applyCurve((lowFrom - turned) / lowFrom, curve);
    } else {
      value = 0;
    }
    return true;
  }
};

// The two tilts. Their CC numbers are the defaults: 3 and 4, and 14 and 15 for the low sides
// when they are split. The settings page can change them (see README).
Tilt tilts[2] = {Tilt(3, 14), Tilt(4, 15)};
Tilt &tiltA = tilts[0];
Tilt &tiltB = tilts[1];

// The positions have a number: 0 A lowest ("from"), 1 A highest ("to"), 2 B lowest, 3 B highest,
// 4 A rest, 5 B rest.
const uint8_t tiltPositionCount = 6;
Tilt &tiltOfPosition(uint8_t number) {
  return tilts[(number < 4) ? number / 2 : number - 4];
}
float *tiltPosition(uint8_t number) {
  Tilt &tilt = tiltOfPosition(number);
  if (number >= 4) return tilt.rest;
  return (number % 2 == 0) ? tilt.from : tilt.to;
}

// Taking a position, for the settings page: the acceleration is averaged over tiltTakeReads
// reads while the device is held still. tiltTakeStart() begins, readAccelerometer() does the
// reads, and tiltTake says how it went.
const uint8_t tiltTakeReads = 50;             // half a second
const float tiltTakeSpread = 0.25;            // g. More than this between the reads on one axis: the device moved
const float tiltTakeLightest = 0.7;           // g. The average has to be about 1 g: gravity and nothing else
const float tiltTakeHeaviest = 1.3;

enum TiltTake : uint8_t { TILT_TAKE_IDLE, TILT_TAKE_RUNNING, TILT_TAKE_DONE, TILT_TAKE_MOVED };
TiltTake tiltTake = TILT_TAKE_IDLE;
uint8_t tiltTakeNumber = 0;         // the position being taken, see tiltPosition()
uint8_t tiltTakeCount = 0;
float tiltTakeSum[3];
float tiltTakeLow[3];
float tiltTakeHigh[3];

// Taps. The chip reports the first tap of a double tap as a single tap, so a single tap
// only acts after singleTapDelay, which gives a double tap the time to cancel it.
// It must be longer than the chip's double tap latency + window (100 ms + 250 ms, set below).
const unsigned long singleTapDelay = 400;     // ms
const unsigned long tapLockout = 150;         // ms after a double tap during which single taps are ignored

bool tapPending = false;
unsigned long tapPendingSince = 0;
bool doubleTapSeen = false;
unsigned long lastDoubleTap = 0;

unsigned long lastTiltFilter = 0;   // micros()

// latest values, kept for the visualizer and the settings page
float accelG[3] = {0, 0, 0};        // x, y, z in g
uint8_t tapEvents = 0;              // what happened in the last read: bit 0 = single tap acted, bit 1 = double tap

// Returns false if no accelerometer answers on the I2C bus.
bool accelerometerSetup() {
  // the positions saved earlier (settings.h)
  tiltA.prepare();
  tiltB.prepare();

  Wire.begin();
  Wire.beginTransmission(ADXL345_I2C_ADDR);
  if (Wire.endTransmission() != 0) {
    return false;
  }

  adxl.powerOn();

  // taps are felt on the Z axis only
  adxl.setTapDetectionOnX(0);
  adxl.setTapDetectionOnY(0);
  adxl.setTapDetectionOnZ(1);

  // what counts as a tap, and as a double tap (each value is 0 to 255)
  adxl.setTapThreshold(50);         // how hard: 62.5 mg per step
  adxl.setTapDuration(15);          // how short: 625 us per step
  adxl.setDoubleTapLatency(80);     // pause after the first tap: 1.25 ms per step, so 100 ms
  adxl.setDoubleTapWindow(200);     // the second tap has to come within: 1.25 ms per step, so 250 ms

  // switch tap and double tap detection on. The chip's interrupt pins are not wired:
  // readAccelerometer() asks the chip what happened instead.
  adxl.setInterrupt(ADXL345_INT_SINGLE_TAP_BIT, 1);
  adxl.setInterrupt(ADXL345_INT_DOUBLE_TAP_BIT, 1);

  return true;
}

// Start taking the position with this number (see tiltPosition) from where the device is now.
void tiltTakeStart(uint8_t number) {
  tiltTakeNumber = number;
  tiltTakeCount = 0;
  tiltTake = TILT_TAKE_RUNNING;
}

// One more read for the position being taken. After the last one: keep the average as the
// position, unless the device moved meanwhile.
void tiltTakeRead() {
  for (uint8_t i = 0; i < 3; i++) {
    float g = accelG[i];
    if (tiltTakeCount == 0) {
      tiltTakeSum[i] = 0;
      tiltTakeLow[i] = g;
      tiltTakeHigh[i] = g;
    }
    tiltTakeSum[i] += g;
    if (g < tiltTakeLow[i]) tiltTakeLow[i] = g;
    if (g > tiltTakeHigh[i]) tiltTakeHigh[i] = g;
  }
  if (++tiltTakeCount < tiltTakeReads) return;

  float average[3];
  bool still = true;
  for (uint8_t i = 0; i < 3; i++) {
    average[i] = tiltTakeSum[i] / tiltTakeCount;
    if (tiltTakeHigh[i] - tiltTakeLow[i] > tiltTakeSpread) {
      still = false;
    }
  }
  float weight = sqrtf(dot3(average, average));
  if (!still || weight < tiltTakeLightest || weight > tiltTakeHeaviest) {
    tiltTake = TILT_TAKE_MOVED;
    return;
  }

  float *position = tiltPosition(tiltTakeNumber);
  for (uint8_t i = 0; i < 3; i++) {
    position[i] = average[i];
  }
  Tilt &tilt = tiltOfPosition(tiltTakeNumber);
  tilt.prepare();
  tilt.smooth.reset();              // start from where the device is on the new movement,
  tilt.lastSent = CC_NOT_SENT;      // and send that right away
  tilt.lastSentLow = CC_NOT_SENT;
  tiltTake = TILT_TAKE_DONE;
}

// Read tilt and taps once. Called from loop() every accelPeriod milliseconds.
void readAccelerometer() {
  double xyz[3];                    // acceleration in g
  tapEvents = 0;

  // The acceleration is only read while a tilt mode is on, or while the visualizer or the
  // settings page is watching, to keep the I2C bus free for breath.
  if (tiltMode != 0 || vizActive || webWatching || tiltTake == TILT_TAKE_RUNNING) {
    adxl.getAcceleration(xyz);
    accelG[0] = xyz[0];
    accelG[1] = xyz[1];
    accelG[2] = xyz[2];

    if (tiltTake == TILT_TAKE_RUNNING) {
      tiltTakeRead();
    }

    unsigned long nowUs = micros();
    float dtMs = (nowUs - lastTiltFilter) / 1000.0f;
    lastTiltFilter = nowUs;

    // tiltMode: 0 no tilt, 1 A, 2 B, 3 A and B. So bit 0 is A and bit 1 is B.
    for (uint8_t i = 0; i < 2; i++) {
      Tilt &tilt = tilts[i];
      float value;
      if (!tilt.position(accelG, value)) {
        continue;                   // nothing to tell right now: the last value stays
      }
      if (useFiltering) {
        value = tilt.smooth.update(value, dtMs, filterMinCutoff, filterBeta);
      }
      tilt.out = value;
      if (!(tiltMode & (1 << i))) {
        continue;
      }
      // a split tilt sends its two sides: the one the device is not on gets 0
      bool sent = sendCCIfChanged(tilt.cc, (value > 0) ? value : 0, tilt.lastSent);
      if (tilt.split && sendCCIfChanged(tilt.ccLow, (value < 0) ? -value : 0, tilt.lastSentLow)) {
        sent = true;
      }
      if (sent && debugSerial) {
        Serial.print(i == 0 ? "tilt A: " : "tilt B: ");
        Serial.println(value);
      }
    }
  }

  // what the chip detected since the last read (reading it also clears the tap flags in the chip)
  byte interrupts = adxl.getInterruptSource();
  unsigned long now = millis();

  // double tap: next tilt mode (see tiltMode above), and sending is switched on
  if (adxl.triggered(interrupts, ADXL345_DOUBLE_TAP)) {
    if (debugSerial) {
      Serial.println("double tap");
    }
    tapEvents |= 2;
    tapPending = false;             // its first tap was not a single tap after all
    doubleTapSeen = true;
    lastDoubleTap = now;
    tiltMode = (tiltMode + 1) % 4;
    sendSensorData = true;
    for (Tilt &tilt : tilts) {
      tilt.lastSent = CC_NOT_SENT;  // send the selected tilt right away
      tilt.lastSentLow = CC_NOT_SENT;
      tilt.smooth.reset();          // and start its smoothing from the current position
    }

  // single tap: wait and see whether a double tap follows.
  // The chip can also report the second tap of a double tap as a single tap: ignore that one.
  } else if (adxl.triggered(interrupts, ADXL345_SINGLE_TAP)) {
    bool partOfDoubleTap = doubleTapSeen && (now - lastDoubleTap < tapLockout);
    if (!partOfDoubleTap && !tapPending) {
      tapPending = true;
      tapPendingSince = now;
    }
  }

  // single tap, once no double tap followed it: stop sending (which freezes the current
  // values), or start again
  if (tapPending && now - tapPendingSince >= singleTapDelay) {
    if (debugSerial) {
      Serial.println("single tap");
    }
    tapEvents |= 1;
    tapPending = false;
    sendSensorData = !sendSensorData;
  }
}
