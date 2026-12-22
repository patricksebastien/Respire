// Playing mode "controller": breath and tilt as MIDI controllers.
// What Respire always did, and the mode it is in unless another one is chosen.
// Included from modes.h.
//
// Every value is sent as a control change when it changes (see sendCCIfChanged in
// respire_util.h). The tilts are only sent while switched on with double taps (tiltMode).

void controllerBreath() {
  // (the values printed are in steps: 0..127, or 0..16383 with fine steps)
  if (sendCCIfChanged(ccBlow, blowOut, lastBlowSent) && debugSerial) {
    Serial.print("blowValue : ");
    Serial.println(lastBlowSent);
  }
  if (sendCCIfChanged(ccSuck, suckOut, lastSuckSent) && debugSerial) {
    Serial.print("suckValue : ");
    Serial.println(lastSuckSent);
  }
}

void controllerTilt(uint8_t which) {
  // tiltMode: 0 no tilt, 1 A, 2 B, 3 A and B. So bit 0 is A and bit 1 is B.
  if (!(tiltMode & (1 << which))) {
    return;
  }
  Tilt &tilt = tilts[which];
  float value = tilt.out;
  // a split tilt sends its two sides: the one the device is not on gets 0
  bool sent = sendCCIfChanged(tilt.cc, (value > 0) ? value : 0, tilt.lastSent);
  if (tilt.split && sendCCIfChanged(tilt.ccLow, (value < 0) ? -value : 0, tilt.lastSentLow)) {
    sent = true;
  }
  if (sent && debugSerial) {
    Serial.print(which == 0 ? "tilt A: " : "tilt B: ");
    Serial.println(value);
  }
}

// A controller that is paused keeps its last value: there is nothing to end.
void controllerSilence() {
}

// Every controller goes out again with its next reading
void controllerReset() {
  lastBlowSent = CC_NOT_SENT;
  lastSuckSent = CC_NOT_SENT;
  for (Tilt &tilt : tilts) {
    tilt.lastSent = CC_NOT_SENT;
    tilt.lastSentLow = CC_NOT_SENT;
  }
}
