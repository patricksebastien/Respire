// Live data for the visualizer app (tools/visualizer/respire_visualizer.py)
//
// The app asks for data by sending a 4 byte "hello" to this device once a second. While the
// hellos keep coming, one packet goes back for every breath reading, plus a slower "info"
// packet once a second. When the app is closed the hellos stop and so does the stream, so
// nothing is sent during normal playing.
//
// The stream runs next to the MIDI messages for TouchOSC Bridge and does not replace them.
// It does not need the bridge: it also runs while the device is still looking for it, and the
// info packet says whether the bridge has been found.
//
// Both packets are raw structs: little endian, no padding. The app unpacks them with the same
// layout (DATA and INFO in respire_visualizer.py). Change both together.

const uint16_t vizPort = 9750;                // UDP port this device listens on for the hello
const unsigned long vizPollPeriod = 200;      // ms between checks for a hello
const unsigned long vizTimeout = 3000;        // ms without a hello before the stream stops
const unsigned long vizInfoPeriod = 1000;     // ms between info packets

struct __attribute__((packed)) VizData {
  char magic[4];            // "RSD2"
  uint32_t seq;             // counts packets, so the app can tell when some were lost
  uint32_t timeUs;          // micros()
  float pressure;           // latest reading, in the sensor's kPa scale
  float blowTarget;         // 0..127, before smoothing
  float suckTarget;
  float blow;               // 0..127, after smoothing
  float suck;
  float accel[3];           // x, y, z in g
  float tiltA;              // 0..127, after smoothing. Of a split tilt -127..127: below 0 is its low side
  float tiltB;
  float blowSent;           // last value sent as MIDI, as 0..127: with fine steps it is not a whole
  float suckSent;           // number. Not a number (NAN) = none yet
  float tiltASent;          // of a split tilt -127..127, like tiltA
  float tiltBSent;
  uint8_t breathState;      // 0 rest, 1 blow, 2 suck
  uint8_t tiltMode;         // tiltMode: 0 off, 1 A, 2 B, 3 A and B
  uint8_t flags;            // bit 0 sending is on (not paused by a tap)
                            // bit 1 this reading was skipped by the flip guard
                            // bit 2 the reading is past the sensor's limit
                            // bit 3 new breath reading, bit 4 new accelerometer reading
  uint8_t taps;             // since the previous packet: bit 0 single tap, bit 1 double tap
};
static_assert(sizeof(VizData) == 72, "the visualizer app expects 72 bytes");

struct __attribute__((packed)) VizInfo {
  char magic[4];            // "RSI2"
  float restLow;
  float restHigh;
  float blowLimit;
  float suckLimit;
  float restNoise;
  float conversionMs;
  float rateLoops;          // per second
  float rateReadings;
  float rateMessages;
  float rateErrors;
  float filterMinCutoff;
  float filterBeta;
  float sendHysteresis;
  uint16_t oversampling;
  uint16_t factoryOversampling;
  uint8_t flags;            // bit 0 pressure sensor on, bit 1 accelerometer on,
                            // bit 2 filtering on, bit 3 TouchOSC Bridge found, bit 4 fine steps on
  uint8_t tiltFlags;        // bit 0 tilt A has its two positions and can be used, bit 1 tilt B,
                            // bit 2 tilt A is split, bit 3 tilt B
  uint8_t ccBlow;
  uint8_t ccSuck;
  uint8_t ccTiltA;
  uint8_t ccTiltB;
  uint8_t ccTiltALow;       // the low sides, when split
  uint8_t ccTiltBLow;
};
static_assert(sizeof(VizInfo) == 68, "the visualizer app expects 68 bytes");

WiFiUDP vizUdp;
IPAddress vizIp;                    // where the app is
uint16_t vizRemotePort = 0;
bool vizListening = false;
unsigned long vizLastPoll = 0;      // millis()
unsigned long vizLastHello = 0;
unsigned long vizLastInfo = 0;
uint32_t vizSeq = 0;
uint8_t vizTaps = 0;                // taps seen since the last data packet

// For the debugTiming printout: what the stream is doing right now.
const char *vizStatus() {
  if (!useVisualizer) return "off (not allowed in the settings page)";
  if (!vizListening) return "cannot open its port";
  return vizActive ? "connected" : "waiting for the app";
}

void vizSendInfo() {
  VizInfo info;
  memcpy(info.magic, "RSI2", 4);
  info.restLow = restLow;
  info.restHigh = restHigh;
  info.blowLimit = blowLimit;
  info.suckLimit = suckLimit;
  info.restNoise = restNoise;
  info.conversionMs = conversionTypical / 1000.0f;
  info.rateLoops = rateLoops;
  info.rateReadings = rateReadings;
  info.rateMessages = rateMessages;
  info.rateErrors = rateErrors;
  info.filterMinCutoff = filterMinCutoff;
  info.filterBeta = filterBeta;
  info.sendHysteresis = sendHysteresis;
  info.oversampling = usedOversampling;
  info.factoryOversampling = factoryOversampling;
  info.flags = (usePressureSensor ? 1 : 0) | (useAccelerometerSensor ? 2 : 0) |
               (useFiltering ? 4 : 0) | (bridgeFound ? 8 : 0) | (useFineSteps ? 16 : 0);
  info.tiltFlags = (tiltA.usable ? 1 : 0) | (tiltB.usable ? 2 : 0) |
                   (tiltA.split ? 4 : 0) | (tiltB.split ? 8 : 0);
  info.ccBlow = ccBlow;
  info.ccSuck = ccSuck;
  info.ccTiltA = tiltA.cc;
  info.ccTiltB = tiltB.cc;
  info.ccTiltALow = tiltA.ccLow;
  info.ccTiltBLow = tiltB.ccLow;
  vizUdp.beginPacket(vizIp, vizRemotePort);
  vizUdp.write((const uint8_t *)&info, sizeof(info));
  vizUdp.endPacket();
}

// Call on every pass of loop(). Checks five times a second whether the app is asking for data.
void vizPoll() {
  unsigned long now = millis();
  if (now - vizLastPoll < vizPollPeriod) return;
  vizLastPoll = now;

  if (!vizListening) {
    vizListening = vizUdp.begin(vizPort);
    if (!vizListening) return;
  }

  if (vizUdp.parsePacket() >= 4) {
    char hello[4];
    vizUdp.read(hello, 4);
    if (memcmp(hello, "RSV1", 4) == 0) {
      vizIp = vizUdp.remoteIP();
      vizRemotePort = vizUdp.remotePort();
      vizLastHello = now;
      if (!vizActive) {
        vizActive = true;
        vizTaps = 0;
        vizLastInfo = now - vizInfoPeriod;      // send the info packet right away
        if (debugTiming || debugSerial) {
          Serial.print("visualizer connected from ");
          Serial.println(vizIp);
        }
      }
    }
  }
  vizUdp.flush();                               // drop the rest of the packet

  if (vizActive && now - vizLastHello > vizTimeout) {
    vizActive = false;                          // the app was closed
    if (debugTiming || debugSerial) {
      Serial.println("visualizer closed");
    }
  }
  if (vizActive && now - vizLastInfo >= vizInfoPeriod) {
    vizLastInfo = now;
    vizSendInfo();
  }
}

// What a tilt last sent, the way its value is given: 0..127, or -127..127 when it is split
// (the side that is above 0 counts; the other one is at 0 then). NAN: nothing yet.
float vizTiltSent(const Tilt &tilt) {
  float sent = sentAsMidi(tilt.cc, tilt.lastSent);
  if (!tilt.split) return sent;
  float sentLow = sentAsMidi(tilt.ccLow, tilt.lastSentLow);
  if (isnan(sent) && isnan(sentLow)) return NAN;
  if (sent > 0) return sent;
  return (sentLow > 0) ? -sentLow : 0;
}

// Call after the sensors were read, while vizActive. Sends one packet per breath reading
// (per tilt reading if there is no pressure sensor).
void vizSend(bool newBreath, bool newAccel) {
  if (newAccel) {
    vizTaps |= tapEvents;
  }
  if (!newBreath && !(newAccel && !usePressureSensor)) return;

  VizData data;
  memcpy(data.magic, "RSD2", 4);
  data.seq = vizSeq++;
  data.timeUs = micros();
  data.pressure = lastReading;
  data.blowTarget = blowTarget;
  data.suckTarget = suckTarget;
  data.blow = blowOut;
  data.suck = suckOut;
  data.accel[0] = accelG[0];
  data.accel[1] = accelG[1];
  data.accel[2] = accelG[2];
  data.tiltA = tiltA.out;
  data.tiltB = tiltB.out;
  data.blowSent = sentAsMidi(ccBlow, lastBlowSent);
  data.suckSent = sentAsMidi(ccSuck, lastSuckSent);
  data.tiltASent = vizTiltSent(tiltA);
  data.tiltBSent = vizTiltSent(tiltB);
  data.breathState = breathState;
  data.tiltMode = tiltMode;
  data.flags = (sendSensorData ? 1 : 0) | (flipSkipped > 0 ? 2 : 0) | (pastLimit ? 4 : 0) |
               (newBreath ? 8 : 0) | (newAccel ? 16 : 0);
  data.taps = vizTaps;
  vizTaps = 0;
  vizUdp.beginPacket(vizIp, vizRemotePort);
  vizUdp.write((const uint8_t *)&data, sizeof(data));
  vizUdp.endPacket();
}
