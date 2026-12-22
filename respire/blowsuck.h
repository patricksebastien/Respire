// Breath: XGZP6897D I2C pressure sensor -> blow / suck MIDI control changes
//
// Nothing in here waits. readBreath() is called on every pass of loop(): it keeps the
// sensor converting all the time and sends a value as soon as a new reading is ready.

#define PRESSURE_SENSOR_ADDR 0x6D

// MIDI. These are the defaults; the settings page can change them (see README).
uint8_t ccBlow = 2;                 // breath controller
uint8_t ccSuck = 1;                 // mod wheel

// Pressure scale. Readings are in the sensor's kPa scale (24 bit value * kpaPerCount).
// What was observed on the device:
//   rest: about +0.56 .. +0.63 with a hole in the tube, about +0.70 without
//   blow: rises to +65.54; blown even harder, the reading flips to -57.11
//   suck: falls to -57.11; sucked even harder, it flips to +65.54, then back to -57.11
// So +65.54 and -57.11 both mean "past the sensor's limit", whichever way you were going.
const float kpaPerCount = 0.0000078125;
const float blowLimit = 65.53;      // highest usable reading
const float suckLimit = -57.10;     // lowest usable reading

// Rest level. Measured at power-up (nobody blowing), and again when the settings page asks for
// it. The value written here is the fallback if measuring fails.
float restLevel = 0.61;
float restNoise = 0;                // how much the reading moved while measuring rest
float restMargin = 0.10;            // smallest dead band on each side of the rest level.
                                    // Default; the settings page can change it
float restLow = 0.51;               // at or below this = sucking   (see applyRestBand)
float restHigh = 0.71;              // at or above this = blowing
const float restSpreadMax = 0.30;   // the readings must stay within this while measuring rest
const float restPlausible = 5.0;    // a rest level further from zero than this is not believable

// Full scale: the pressures that give the highest blow and suck values (127). By default they
// are the sensor's limits, so the whole range of the sensor is used. The settings page can
// bring them closer to rest, so that the highest value is reached without blowing as hard.
float blowFull = blowLimit;
float suckFull = suckLimit;
const float fullScaleGap = 0.5;     // full scale stays at least this far outside the rest band, whatever was entered

// Response curves, -1 .. 1 (see applyCurve in respire_util.h): 0 is a straight line, above 0
// high values are reached sooner, below 0 the start is softer. Defaults; the settings page
// can change them.
float blowCurve = 0;
float suckCurve = 0;

// Strongest blow and suck seen since resetPeaks(). The settings page shows them, to help
// choose the full scale.
float peakBlow = 0.61;
float peakSuck = 0.61;

// Guard against the sign flip described above. A reading is skipped when it jumps more than
// flipJump in one sample, either to the other side of rest or away from the sensor's limit.
// At most flipSkipMax readings are skipped in a row, so a real sudden change still gets
// through, a few samples late.
const float flipJump = 20.0;
const float nearLimit = 3.0;        // this close to a limit counts as "at the limit"
const uint8_t flipSkipMax = 2;      // 0 = guard off

const unsigned long pressureTimeoutMs = 100;  // give up on a measurement after this long
const unsigned long pressureRetryMs = 100;    // after an error, wait this long before trying again

// oversampling settings of the sensor, by their code in register 0xA6 bits 2..0 (datasheet)
const uint16_t oversamplingOfCode[8] = {1024, 2048, 4096, 8192, 256, 512, 16384, 32768};

enum PressureResult { PRESSURE_WAIT, PRESSURE_READY, PRESSURE_ERROR };

enum BreathState { BREATH_REST, BREATH_BLOW, BREATH_SUCK };
BreathState breathState = BREATH_REST;
float blowTarget = 0;               // 0..127, before smoothing
float suckTarget = 0;
float blowOut = 0;                  // 0..127, after smoothing: what the sent value is rounded from
float suckOut = 0;
float lastReading = 0;              // latest reading, accepted or not (for the visualizer)
float lastPress = 0;                // last reading that was accepted
bool pastLimit = false;             // the last accepted reading was past the sensor's limit
uint8_t flipSkipped = 0;            // readings skipped in a row by the flip guard
uint16_t lastBlowSent = CC_NOT_SENT; // in steps, see sendCCIfChanged
uint16_t lastSuckSent = CC_NOT_SENT;
Smoother blowSmooth;
Smoother suckSmooth;
unsigned long lastBreathFilter = 0; // micros()

bool pressureConfigured = false;
bool conversionRunning = false;
unsigned long conversionStarted = 0;    // micros()
unsigned long conversionTypical = 0;    // usual length of one conversion in microseconds (learned)
bool pressureErrorSeen = false;
unsigned long lastPressureError = 0;    // millis()
unsigned long lastPressureWarning = 0;  // millis()
uint16_t factoryOversampling = 0;       // what the sensor was set to before we touched it
uint16_t usedOversampling = 0;

// Write one register of the sensor, and read some (cf = CFSensor, the maker of the XGZP6897D).
// Both return false when the sensor does not answer.
bool cfWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(PRESSURE_SENSOR_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool cfRead(uint8_t reg, uint8_t *buffer, uint8_t count) {
  Wire.beginTransmission(PRESSURE_SENSOR_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((uint8_t)PRESSURE_SENSOR_ADDR, count) != count) return false;
  for (uint8_t i = 0; i < count; i++) {
    buffer[i] = Wire.read();
  }
  return true;
}

// Set up the sensor's registers. Needed once after the sensor powers up, not before every reading.
bool configurePressureSensor() {
  // output calibrated data: clear bit 1 of register 0xA5
  uint8_t sysConfig;
  if (!cfRead(0xA5, &sysConfig, 1)) return false;
  if (!cfWrite(0xA5, sysConfig & 0xFD)) return false;

  // oversampling: bits 2..0 of register 0xA6. Less oversampling = faster readings.
  // Only ever lowered: if the sensor is already as fast as allowed, it is left alone.
  uint8_t pConfig;
  if (!cfRead(0xA6, &pConfig, 1)) return false;
  uint16_t current = oversamplingOfCode[pConfig & 0x07];
  if (factoryOversampling == 0) {
    factoryOversampling = current;
  }
  usedOversampling = current;
  if (pressureOversamplingMax > 0 && current > pressureOversamplingMax) {
    int best = -1;                              // highest setting that is still allowed
    for (uint8_t code = 0; code < 8; code++) {
      if (oversamplingOfCode[code] <= pressureOversamplingMax &&
          (best < 0 || oversamplingOfCode[code] > oversamplingOfCode[best])) {
        best = code;
      }
    }
    if (best >= 0) {
      if (!cfWrite(0xA6, (pConfig & 0xF8) | best)) return false;
      usedOversampling = oversamplingOfCode[best];
    }
  }

  conversionRunning = false;
  conversionTypical = 0;
  return true;
}

PressureResult pressureFailed() {
  pressureConfigured = false;                   // set the sensor up again before the next try
  conversionRunning = false;
  pressureErrorSeen = true;
  lastPressureError = millis();
  timingErrors++;
  return PRESSURE_ERROR;
}

// Keep the sensor converting and fetch a reading when one is ready. Never waits.
// PRESSURE_READY: pressure holds a new reading, in the sensor's kPa scale.
PressureResult pollPressure(float &pressure) {
  if (!pressureConfigured) {
    if (pressureErrorSeen && millis() - lastPressureError < pressureRetryMs) return PRESSURE_ERROR;
    pressureConfigured = configurePressureSensor();
    if (!pressureConfigured) return pressureFailed();
  }

  if (!conversionRunning) {
    if (!cfWrite(0x30, 0x0A)) return pressureFailed();    // start a temperature + pressure conversion
    conversionRunning = true;
    conversionStarted = micros();
    return PRESSURE_WAIT;
  }

  // do not ask the sensor before the conversion can be finished: leaves the I2C bus quiet.
  // Asking starts a little early (1/16 of the usual time, at least 0.5 ms) so that the usual
  // time can also be learned downwards.
  unsigned long elapsed = micros() - conversionStarted;
  unsigned long early = conversionTypical / 16;
  if (early < 500) early = 500;
  if (conversionTypical > early && elapsed < conversionTypical - early) return PRESSURE_WAIT;

  // the sensor clears bit 3 of register 0x30 when the conversion is done
  uint8_t status;
  if (!cfRead(0x30, &status, 1)) return pressureFailed();
  if (status & 0x08) {
    if (elapsed > pressureTimeoutMs * 1000UL) return pressureFailed();
    return PRESSURE_WAIT;
  }
  elapsed = micros() - conversionStarted;

  uint8_t data[3];                              // pressure, 24 bit, high byte first
  if (!cfRead(0x06, data, 3)) return pressureFailed();

  // start the next conversion straight away, so the sensor works while we send this one
  if (cfWrite(0x30, 0x0A)) {
    conversionStarted = micros();
  } else {
    pressureFailed();                           // this reading is still good
  }

  // learn how long a conversion takes: follow the shortest seen, creep up slowly otherwise
  if (conversionTypical == 0 || elapsed < conversionTypical) {
    conversionTypical = elapsed;
  } else {
    conversionTypical += (elapsed - conversionTypical) / 64;
  }

  long raw = ((long)data[0] << 16) | ((long)data[1] << 8) | data[2];
  if (raw > 8388608) {                          // sign bit set: negative pressure (two's complement)
    raw -= 16777216;
  }
  pressure = raw * kpaPerCount;
  return PRESSURE_READY;
}

// Wait for one reading. Only used at start-up.
bool readPressureBlocking(float &pressure) {
  unsigned long started = millis();
  while (millis() - started < 2 * pressureTimeoutMs) {
    PressureResult result = pollPressure(pressure);
    if (result == PRESSURE_READY) return true;
    if (result == PRESSURE_ERROR) return false;
  }
  return false;
}

// Put the dead band around the rest level. It is never narrower than the noise that was seen
// while measuring.
void applyRestBand() {
  float margin = (restNoise > restMargin) ? restNoise : restMargin;
  restLow = restLevel - margin;
  restHigh = restLevel + margin;
}

void resetPeaks() {
  peakBlow = restLevel;
  peakSuck = restLevel;
}

// Measure the rest pressure (nobody blowing) and put the dead band around it.
// Keeps what it had if the readings are missing, unsteady or not believable.
bool measureRest() {
  const uint8_t samples = 20;
  float p;
  for (uint8_t attempt = 0; attempt < 3; attempt++) {
    for (uint8_t i = 0; i < 3; i++) {           // let the sensor settle
      readPressureBlocking(p);
    }
    float sum = 0;
    float lowest = 1000;
    float highest = -1000;
    uint8_t got = 0;
    for (uint8_t i = 0; i < samples; i++) {
      if (readPressureBlocking(p)) {
        sum += p;
        if (p < lowest) lowest = p;
        if (p > highest) highest = p;
        got++;
      }
    }
    float rest = sum / samples;
    float spread = highest - lowest;
    if (got == samples && spread <= restSpreadMax && fabs(rest) <= restPlausible) {
      restLevel = rest;
      restNoise = spread;
      applyRestBand();
      return true;
    }
  }
  return false;
}

// Measure the rest pressure again while running: the settings page asks for this. As at
// power-up, the tube has to be left alone. Returns false, and changes nothing, if the readings
// were not steady.
bool remeasureRest() {
  if (!measureRest()) return false;
  // start again from rest
  breathState = BREATH_REST;
  pastLimit = false;
  flipSkipped = 0;
  lastPress = restLevel;
  blowTarget = 0;
  suckTarget = 0;
  resetPeaks();
  return true;
}

// Returns false if the sensor is not answering.
bool pressureSensorSetup() {
  Wire.begin();
  pressureConfigured = configurePressureSensor();
  if (!pressureConfigured) return false;

  bool measured = measureRest();
  applyRestBand();                  // also when not measured: the dead band may have been changed in the settings page
  resetPeaks();
  lastPress = restLevel;
  if (!measured) {
    Serial.println("Rest pressure not measured, using the default thresholds");
  }
  if (debugSerial || debugTiming) {
    Serial.print("pressure oversampling : factory ");
    Serial.print(factoryOversampling);
    Serial.print("X, using ");
    Serial.print(usedOversampling);
    Serial.println("X");
    Serial.print("conversion time : ");
    Serial.print(conversionTypical / 1000.0f);
    Serial.println(" ms");
    Serial.print("rest band : ");
    Serial.print(restLow);
    Serial.print(" .. ");
    Serial.print(restHigh);
    Serial.print("   noise at rest : ");
    Serial.println(restNoise, 4);
  }
  return true;
}

// +1 = blowing, -1 = sucking, 0 = at rest
int breathSide(float p) {
  if (p >= restHigh) return 1;
  if (p <= restLow) return -1;
  return 0;
}

// Turn one pressure reading into the blow and suck targets (0..127).
void updateBreath(float p) {
  bool atLimit = (p > blowLimit || p < suckLimit);

  // flip guard: is this reading believable as the next one?
  bool suspicious = false;
  if (atLimit) {
    // straight from rest to past the limit in one sample
    suspicious = (breathState == BREATH_REST);
  } else if (pastLimit) {
    // coming back from past the limit: expect to re-enter near the limit we were pushing
    float expected = (breathState == BREATH_BLOW) ? blowLimit : suckLimit;
    suspicious = fabs(p - expected) > flipJump;
  } else if (fabs(p - lastPress) > flipJump) {
    bool otherSide = (breathSide(p) * breathSide(lastPress) < 0);
    bool wasAtLimit = (lastPress > blowLimit - nearLimit || lastPress < suckLimit + nearLimit);
    suspicious = otherSide || wasAtLimit;
  }
  if (suspicious && flipSkipped < flipSkipMax) {
    flipSkipped++;
    return;                                     // keep the current targets
  }
  flipSkipped = 0;

  if (atLimit) {
    // past the limit = maximum of whichever direction we were going
    if (breathState == BREATH_REST) {
      breathState = (p > blowLimit) ? BREATH_BLOW : BREATH_SUCK;
    }
    blowTarget = (breathState == BREATH_BLOW) ? 127 : 0;
    suckTarget = (breathState == BREATH_SUCK) ? 127 : 0;
    if (breathState == BREATH_BLOW) {
      peakBlow = blowLimit;
    } else {
      peakSuck = suckLimit;
    }
    pastLimit = true;
    return;
  }

  pastLimit = false;
  lastPress = p;
  if (p > peakBlow) peakBlow = p;
  if (p < peakSuck) peakSuck = p;

  int side = breathSide(p);
  if (side > 0) {
    breathState = BREATH_BLOW;
    float top = restHigh + fullScaleGap;
    if (blowFull > top) top = blowFull;
    blowTarget = curveMidi(scaleToMidi(p, restHigh, top), blowCurve);
    suckTarget = 0;
  } else if (side < 0) {
    breathState = BREATH_SUCK;
    float bottom = restLow - fullScaleGap;
    if (suckFull < bottom) bottom = suckFull;
    blowTarget = 0;
    suckTarget = curveMidi(scaleToMidi(p, restLow, bottom), suckCurve);
  } else {
    breathState = BREATH_REST;                  // released: both go back to 0
    blowTarget = 0;
    suckTarget = 0;
  }
}

// Smooth one of the two breath values. A target of 0 means "not blowing" (or "not sucking"):
// the value then drops to 0 at once instead of gliding there, and the filter starts fresh on
// the next breath, so the first reading of an attack is not held back.
float smoothBreath(Smoother &filter, float target, float dtMs) {
  if (target <= 0) {
    filter.reset();
    return 0;
  }
  return filter.update(target, dtMs, filterMinCutoff, filterBeta);
}

// Call on every pass of loop(). Sends blow / suck when a new reading changes them.
// Returns true when there was a new reading.
bool readBreath() {
  float p;
  PressureResult result = pollPressure(p);
  if (result != PRESSURE_READY) {
    if (result == PRESSURE_ERROR && debugSerial && millis() - lastPressureWarning > 1000) {
      lastPressureWarning = millis();
      Serial.println("pressure sensor: no reading");
    }
    return false;
  }
  timingReadings++;
  lastReading = p;
  updateBreath(p);

  float blow = blowTarget;
  float suck = suckTarget;
  if (useFiltering) {
    unsigned long now = micros();
    float dtMs = (now - lastBreathFilter) / 1000.0f;
    lastBreathFilter = now;
    blow = smoothBreath(blowSmooth, blowTarget, dtMs);
    suck = smoothBreath(suckSmooth, suckTarget, dtMs);
  }
  blowOut = blow;
  suckOut = suck;

  // (the values printed are in steps: 0..127, or 0..16383 with fine steps)
  if (sendCCIfChanged(ccBlow, blow, lastBlowSent) && debugSerial) {
    Serial.print("blowValue : ");
    Serial.println(lastBlowSent);
  }
  if (sendCCIfChanged(ccSuck, suck, lastSuckSent) && debugSerial) {
    Serial.print("suckValue : ");
    Serial.println(lastSuckSent);
  }
  return true;
}
