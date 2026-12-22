// Settings that the settings page (web.h) can change, and that are remembered.
//
// Each one is an ordinary variable of the sketch. It is declared where it always was
// (respire.ino, blowsuck.h, accel.h, respire_util.h, modes.h, battery.h), and the value written there is its
// default. The table below only says which variables the page may change, and within which
// limits. To add one: add a line here and a field with the same name in web_page.h.
//
// A changed setting is saved in the ESP32's preferences under its key. Nothing is saved for a
// setting that was never changed, so a new default in the code reaches it.

enum SettingType : uint8_t { SETTING_BYTE, SETTING_BOOL, SETTING_FLOAT };

struct Setting {
  const char *key;          // its name in the page and in the preferences: 15 characters at most
  SettingType type;
  void *variable;
  float lowest;
  float highest;
};

const Setting settings[] = {
  // playing mode: its number in the table of modes.h
  {"play_mode",     SETTING_BYTE,  &playMode,        0,         playModeCount - 1},
  // the notes of the modes that play notes (notes.h)
  {"note_low",      SETTING_BYTE,  &noteLow,         0,         127},
  {"note_high",     SETTING_BYTE,  &noteHigh,        0,         127},
  {"note_scale",    SETTING_BYTE,  &noteScale,       0,         noteScaleCount - 1},
  {"note_vel_blow", SETTING_BYTE,  &noteVelocityFromBlow, 0,    1},
  {"note_attack_ms", SETTING_BYTE, &noteAttackTime,  0,         100},
  {"note_velocity", SETTING_BYTE,  &noteVelocity,    1,         127},
  {"note_end",      SETTING_BYTE,  &noteEnd,         0,         1},
  {"note_hold",     SETTING_BYTE,  &noteHold,        0,         1},
  // MIDI notes mode (mode_notes.h)
  {"note_aftertouch", SETTING_BYTE, &notesAftertouch, 0,        1},
  // arpeggio mode (mode_arp.h)
  {"arp_bpm",       SETTING_FLOAT, &arpBpm,          arpBpmLowest, arpBpmHighest},
  {"arp_rate",      SETTING_BYTE,  &arpRate,         1,         4},
  {"arp_pattern",   SETTING_BYTE,  &arpPattern,      0,         3},
  {"arp_notes",     SETTING_BYTE,  &arpNotes,        1,         8},
  {"arp_step",      SETTING_BYTE,  &arpStep,         1,         7},
  {"arp_gate",      SETTING_BYTE,  &arpGate,         5,         100},
  // MPE mode (mode_mpe.h)
  {"mpe_channel",   SETTING_BYTE,  &mpeChannel,      1,         16},
  {"mpe_bend_range", SETTING_BYTE, &mpeBendRange,    0,         96},
  // MIDI
  {"cc_blow",       SETTING_BYTE,  &ccBlow,          0,         127},
  {"cc_suck",       SETTING_BYTE,  &ccSuck,          0,         127},
  {"cc_tilt_a",     SETTING_BYTE,  &tiltA.cc,        0,         127},
  {"cc_tilt_b",     SETTING_BYTE,  &tiltB.cc,        0,         127},
  {"cc_tilt_a_low", SETTING_BYTE,  &tiltA.ccLow,     0,         127},
  {"cc_tilt_b_low", SETTING_BYTE,  &tiltB.ccLow,     0,         127},
  {"midi_channel",  SETTING_BYTE,  &midiChannel,     1,         16},
  {"fine_steps",    SETTING_BOOL,  &useFineSteps,    0,         1},
  // breath
  {"rest_margin",   SETTING_FLOAT, &restMargin,      0.02,      2.0},
  {"blow_full",     SETTING_FLOAT, &blowFull,        1.0,       blowLimit},
  {"suck_full",     SETTING_FLOAT, &suckFull,        suckLimit, -1.0},
  {"curve_blow",    SETTING_FLOAT, &blowCurve,       -1.0,      1.0},
  {"curve_suck",    SETTING_FLOAT, &suckCurve,       -1.0,      1.0},
  // tilt
  {"tilt_mode",     SETTING_BYTE,  &tiltModeAtStart, 0,         3},
  {"tilt_a_split",  SETTING_BOOL,  &tiltA.split,     0,         1},
  {"tilt_b_split",  SETTING_BOOL,  &tiltB.split,     0,         1},
  {"curve_tilt_a",  SETTING_FLOAT, &tiltA.curve,     -1.0,      1.0},
  {"curve_tilt_b",  SETTING_FLOAT, &tiltB.curve,     -1.0,      1.0},
  {"tilt_rest_band", SETTING_FLOAT, &tiltRestBand,   0.0,       30.0},
  // tilt positions: x, y and z of each. The page has no fields for these: it has them taken
  // from where the device is (POST /do what=tilt, see web.h)
  {"tilt_a_from_x", SETTING_FLOAT, &tiltA.from[0],   -4.0,      4.0},
  {"tilt_a_from_y", SETTING_FLOAT, &tiltA.from[1],   -4.0,      4.0},
  {"tilt_a_from_z", SETTING_FLOAT, &tiltA.from[2],   -4.0,      4.0},
  {"tilt_a_to_x",   SETTING_FLOAT, &tiltA.to[0],     -4.0,      4.0},
  {"tilt_a_to_y",   SETTING_FLOAT, &tiltA.to[1],     -4.0,      4.0},
  {"tilt_a_to_z",   SETTING_FLOAT, &tiltA.to[2],     -4.0,      4.0},
  {"tilt_b_from_x", SETTING_FLOAT, &tiltB.from[0],   -4.0,      4.0},
  {"tilt_b_from_y", SETTING_FLOAT, &tiltB.from[1],   -4.0,      4.0},
  {"tilt_b_from_z", SETTING_FLOAT, &tiltB.from[2],   -4.0,      4.0},
  {"tilt_b_to_x",   SETTING_FLOAT, &tiltB.to[0],     -4.0,      4.0},
  {"tilt_b_to_y",   SETTING_FLOAT, &tiltB.to[1],     -4.0,      4.0},
  {"tilt_b_to_z",   SETTING_FLOAT, &tiltB.to[2],     -4.0,      4.0},
  {"tilt_a_rest_x", SETTING_FLOAT, &tiltA.rest[0],   -4.0,      4.0},
  {"tilt_a_rest_y", SETTING_FLOAT, &tiltA.rest[1],   -4.0,      4.0},
  {"tilt_a_rest_z", SETTING_FLOAT, &tiltA.rest[2],   -4.0,      4.0},
  {"tilt_b_rest_x", SETTING_FLOAT, &tiltB.rest[0],   -4.0,      4.0},
  {"tilt_b_rest_y", SETTING_FLOAT, &tiltB.rest[1],   -4.0,      4.0},
  {"tilt_b_rest_z", SETTING_FLOAT, &tiltB.rest[2],   -4.0,      4.0},
  // smoothing
  {"filtering",     SETTING_BOOL,  &useFiltering,    0,         1},
  {"filter_cutoff", SETTING_FLOAT, &filterMinCutoff, 0.05,      50.0},
  {"filter_beta",   SETTING_FLOAT, &filterBeta,      0.0,       2.0},
  {"hysteresis",    SETTING_FLOAT, &sendHysteresis,  0.0,       1.0},
  // visualizer
  {"viz_stream",    SETTING_BOOL,  &useVisualizer,   0,         1},
  // battery (a pin that cannot be measured counts as none, see batteryPinUsable)
  {"battery_pin",   SETTING_BYTE,  &batteryPin,      0,         39},
  {"battery_ratio", SETTING_FLOAT, &batteryRatio,    1.0,       10.0},
};
const uint8_t settingCount = sizeof(settings) / sizeof(settings[0]);
float settingDefault[settingCount];   // the values written in the code, noted by settingsLoad()

// Every setting is handled as a number, whatever its type: a bool is 0 or 1.
float settingGet(const Setting &s) {
  switch (s.type) {
    case SETTING_BYTE: return *(uint8_t *)s.variable;
    case SETTING_BOOL: return *(bool *)s.variable ? 1 : 0;
    default:           return *(float *)s.variable;
  }
}

void settingSet(const Setting &s, float value) {
  switch (s.type) {
    case SETTING_BYTE: *(uint8_t *)s.variable = (uint8_t)value; break;
    case SETTING_BOOL: *(bool *)s.variable = (value != 0); break;
    default:           *(float *)s.variable = value; break;
  }
}

// Within its limits, and a whole number where the setting is one
bool settingValid(const Setting &s, float value) {
  if (isnan(value) || isinf(value) || value < s.lowest || value > s.highest) return false;
  if (s.type != SETTING_FLOAT && value != floorf(value)) return false;
  return true;
}

// Remember the current value of one setting
void settingStore(const Setting &s) {
  switch (s.type) {
    case SETTING_BYTE: preferences.putUChar(s.key, *(uint8_t *)s.variable); break;
    case SETTING_BOOL: preferences.putBool(s.key, *(bool *)s.variable); break;
    default:           preferences.putFloat(s.key, *(float *)s.variable); break;
  }
}

// Remember the current value of the setting that lives in this variable
void settingStoreOf(const void *variable) {
  for (uint8_t i = 0; i < settingCount; i++) {
    if (settings[i].variable == variable) {
      settingStore(settings[i]);
    }
  }
}

// At start-up: take over what was saved earlier. Anything not saved, or saved with a value
// that is no longer allowed, keeps its default.
void settingsLoad() {
  for (uint8_t i = 0; i < settingCount; i++) {
    const Setting &s = settings[i];
    settingDefault[i] = settingGet(s);
    if (!preferences.isKey(s.key)) continue;
    float saved;
    switch (s.type) {
      case SETTING_BYTE: saved = preferences.getUChar(s.key, (uint8_t)settingDefault[i]); break;
      case SETTING_BOOL: saved = preferences.getBool(s.key, settingDefault[i] != 0) ? 1 : 0; break;
      default:           saved = preferences.getFloat(s.key, settingDefault[i]); break;
    }
    if (settingValid(s, saved)) {
      settingSet(s, saved);
    }
  }
}

// Every setting back to the value written in the code, and nothing remembered any more
void settingsReset() {
  for (uint8_t i = 0; i < settingCount; i++) {
    settingSet(settings[i], settingDefault[i]);
    if (preferences.isKey(settings[i].key)) {
      preferences.remove(settings[i].key);
    }
  }
}
