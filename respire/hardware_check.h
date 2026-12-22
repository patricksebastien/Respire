// A look at the hardware: http://respire.local/hardware
//
// Made to answer one question: can this board measure its own battery? An ESP32 cannot see the
// battery by itself: what it runs on is the steady 3.3 V behind the regulator. It only knows
// the battery voltage if the board brings it to one of its analog pins (through two resistors
// that halve it), or if there is a battery chip on the I2C bus. So the report lists what is on
// the analog pins and which I2C addresses answer. A battery on a pin can be shown in the
// settings page: see battery.h.
//
// Only the eight analog pins that work while WiFi is on are read: GPIO 32 to 39. The others
// (GPIO 0, 2, 4, 12 to 15, 25 to 27) cannot be measured with WiFi on, so a battery on one of
// those would be of no use here. Reading a pin changes nothing: it is an input.
//
// loop() does the measuring (see webRequests() in web.h), which holds it up for about 0.1 s.

#include <esp_adc_cal.h>

const uint8_t hardwarePins[] = {32, 33, 34, 35, 36, 37, 38, 39};
const uint8_t hardwareReads = 64;             // readings of each pin, 0.2 ms apart
const uint8_t hardwareReadsFirst = 4;         // ... after these, which still carry the pin before

char hardwareReport[1400];                    // written by loop(), sent once it is complete

// Add to the end of the report. What does not fit is left out.
void hardwareReportAdd(const char *format, ...) {
  size_t used = strlen(hardwareReport);
  va_list values;
  va_start(values, format);
  vsnprintf(hardwareReport + used, sizeof(hardwareReport) - used, format, values);
  va_end(values);
}

void hardwareCheck() {
  hardwareReport[0] = 0;
  hardwareReportAdd("Respire hardware check\n\nChip %s revision %d, %d MB of flash memory\n\n",
                    ESP.getChipModel(), ESP.getChipRevision(),
                    (int)(ESP.getFlashChipSize() / (1024 * 1024)));

  // the chip's own table for turning a reading into volts (analogRead uses 12 bits and the
  // widest range, "11 dB", unless told otherwise, and nothing here tells it otherwise)
  esp_adc_cal_characteristics_t toVolts;
  esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_11, ADC_WIDTH_BIT_12, 1100, &toVolts);

  hardwareReportAdd("Analog pins, %d readings each: volts (lowest to highest), and the reading itself, 0 to 4095.\n"
                    "The volts are only right between 0.15 and 3.1: a reading of 0 shows as 0.14 V.\n"
                    "A pin with nothing on it sits near 0 or wanders. A battery behind two resistors\n"
                    "that halve it holds steady somewhere between 1.5 and 2.1 V.\n", hardwareReads);
  for (uint8_t pin : hardwarePins) {
    for (uint8_t i = 0; i < hardwareReadsFirst; i++) {
      analogRead(pin);
    }
    uint32_t sum = 0;
    uint16_t lowest = 4095, highest = 0;
    for (uint8_t i = 0; i < hardwareReads; i++) {
      uint16_t reading = analogRead(pin);
      sum += reading;
      if (reading < lowest) lowest = reading;
      if (reading > highest) highest = reading;
      delayMicroseconds(200);
    }
    uint16_t mean = (sum + hardwareReads / 2) / hardwareReads;
    hardwareReportAdd("GPIO %d: %.2f V (%.2f to %.2f), reading %d (%d to %d)\n", pin,
                      esp_adc_cal_raw_to_voltage(mean, &toVolts) / 1000.0f,
                      esp_adc_cal_raw_to_voltage(lowest, &toVolts) / 1000.0f,
                      esp_adc_cal_raw_to_voltage(highest, &toVolts) / 1000.0f,
                      mean, lowest, highest);
  }

  // every address that answers to its name on the I2C bus
  hardwareReportAdd("\nI2C addresses that answer (0x%02X is the pressure sensor, 0x%02X the accelerometer):",
                    PRESSURE_SENSOR_ADDR, ADXL345_I2C_ADDR);
  uint8_t found = 0;
  for (uint8_t address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      hardwareReportAdd(" 0x%02X", address);
      found++;
    }
  }
  hardwareReportAdd(found ? "\n" : " none\n");
}
