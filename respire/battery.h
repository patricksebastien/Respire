// Battery level, for the settings page
//
// An ESP32 cannot see its battery by itself: what it runs on is the steady 3.3 V behind the
// regulator. Many boards with a battery connector therefore bring the battery to an analog pin,
// through two resistors that halve its voltage. GPIO 35 is the usual pin. On such a board the
// settings page shows the battery's voltage and about how full it is.
//
// Does this board have it, and on which pin? http://respire.local/hardware shows what is on
// each analog pin (hardware_check.h). A pin with nothing on it reads next to nothing, and then
// no battery is shown.
//
// How full the battery is, is worked out from its voltage alone, so it is a rough guide:
//   - the voltage sags while the battery is used, and comes back when it rests
//   - on the charger the voltage is the charger's: it reads full, or nearly, whatever is in it
//   - the ESP32 measures a voltage to within a few percent. To correct it, measure the battery
//     with a voltmeter and change batteryRatio in proportion
//
// The battery is only measured while the settings page is open (see loop()): it costs nothing
// while playing.

#include <esp_adc_cal.h>

uint8_t batteryPin = 35;                      // (*) GPIO the battery is measured on: 32 to 39, the analog pins that
                                              // work while WiFi is on. 0 = it is not measured
float batteryRatio = 2.0;                     // (*) volts at the battery for 1 volt at the pin: 2 with two equal resistors
const unsigned long batteryPeriod = 100;      // time between two readings in milliseconds
const unsigned long batteryStale = 2000;      // nothing read for this long (the page was closed): start over
const float batterySmoothing = 0.05;          // how much of each reading is taken over: the value follows in about 2 s
const uint8_t batteryReadsFirst = 16;         // readings for the first value, which nothing smooths yet
const float batteryLowest = 2.5;              // volts. Outside these two, what is on the pin is not a
const float batteryHighest = 4.5;             // lithium cell, and no battery is shown
const float batteryLowPercent = 15;           // this full or less: the settings page says to charge it

// The voltage of a lithium cell at rest when it is 100 % full, 95 %, 90 % and so on down to 0 %
const float batteryCurve[] = {4.20, 4.15, 4.11, 4.08, 4.02, 3.98, 3.95, 3.91, 3.87, 3.85, 3.84,
                              3.82, 3.80, 3.79, 3.77, 3.75, 3.73, 3.71, 3.69, 3.61, 3.27};
const uint8_t batteryCurvePoints = sizeof(batteryCurve) / sizeof(batteryCurve[0]);

float batteryVolts = 0;                       // at the battery, smoothed
bool batteryMeasured = false;                 // batteryVolts is a measurement
unsigned long lastBatteryRead = 0;            // millis() of the last reading
esp_adc_cal_characteristics_t batteryToVolts; // the chip's own table for turning a reading into volts

bool batteryPinUsable() {
  return batteryPin >= 32 && batteryPin <= 39;
}

// About how full a battery is at this voltage, 0 to 100
float batteryPercentAt(float volts) {
  if (volts >= batteryCurve[0]) return 100;
  for (uint8_t i = 1; i < batteryCurvePoints; i++) {
    if (volts >= batteryCurve[i]) {
      // between two points of the curve, 5 % apart
      float part = (volts - batteryCurve[i]) / (batteryCurve[i - 1] - batteryCurve[i]);
      return 100 - 5 * i + 5 * part;
    }
  }
  return 0;
}

// Is what was measured a battery?
bool batteryFound() {
  return batteryMeasured && batteryVolts >= batteryLowest && batteryVolts <= batteryHighest;
}

float batteryPercent() {
  return batteryFound() ? batteryPercentAt(batteryVolts) : 0;
}

bool batteryLow() {
  return batteryFound() && batteryPercentAt(batteryVolts) <= batteryLowPercent;
}

// The battery's voltage right now, from this many readings of the pin.
// (analogRead uses 12 bits and its widest range, "11 dB", unless told otherwise, and nothing in
// the sketch tells it otherwise: the table in batterySetup() is for those.)
float batteryReadVolts(uint8_t readings) {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < readings; i++) {
    sum += analogRead(batteryPin);
  }
  return esp_adc_cal_raw_to_voltage(sum / readings, &batteryToVolts) / 1000.0f * batteryRatio;
}

// The pin or the ratio was changed: what was measured so far no longer counts
void batteryRestart() {
  batteryMeasured = false;
}

void batterySetup() {
  esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_11, ADC_WIDTH_BIT_12, 1100, &batteryToVolts);
}

// Call on every pass of loop() while the level is looked at. One reading takes well under 0.1 ms.
void readBattery() {
  if (!batteryPinUsable()) {
    batteryMeasured = false;
    return;
  }
  unsigned long now = millis();
  if (!batteryMeasured || now - lastBatteryRead > batteryStale) {
    batteryVolts = batteryReadVolts(batteryReadsFirst);
    batteryMeasured = true;
    lastBatteryRead = now;
  } else if (now - lastBatteryRead >= batteryPeriod) {
    batteryVolts += (batteryReadVolts(1) - batteryVolts) * batterySmoothing;
    lastBatteryRead = now;
  }
}
