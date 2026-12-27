#pragma once
// Small driver for one DS18B20 probe. The common OneWire library does not build on the ESP32-C5.
#include <stdint.h>

inline uint8_t dsCrc(const uint8_t *data, int length) {
  uint8_t crc = 0;
  while (length--) {
    uint8_t b = *data++;
    for (int i = 0; i < 8; i++, b >>= 1) {
      const bool mix = (crc ^ b) & 1;
      crc >>= 1;
      if (mix) crc ^= 0x8C;
    }
  }
  return crc;
}

// Returns false if the nine bytes from the probe are damaged or empty.
inline bool dsDecode(const uint8_t *pad, float &celsius) {
  if (pad[4] == 0x00 || dsCrc(pad, 8) != pad[8]) return false;  // a shorted wire reads all zeros
  celsius = (int16_t)((pad[1] << 8) | pad[0]) / 16.0f;
  return true;
}

#ifdef ARDUINO
#include <Arduino.h>
#include <driver/gpio.h>

class Ds18b20 {
 public:
  explicit Ds18b20(int pin) : pin_((gpio_num_t)pin) {}

  void begin() {
    pinMode(pin_, OUTPUT_OPEN_DRAIN);
    release();
  }

  bool read(float &celsius) {
    if (!reset()) return false;
    write(0xCC);  // talk to the only probe on the wire
    write(0x44);  // measure
    delay(800);   // 12-bit measurement takes up to 750 ms
    if (!reset()) return false;
    write(0xCC);
    write(0xBE);  // read the result
    uint8_t pad[9];
    for (uint8_t &b : pad) b = readByte();
    return dsDecode(pad, celsius);
  }

 private:
  gpio_num_t pin_;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;

  void low() { gpio_set_level(pin_, 0); }
  void release() { gpio_set_level(pin_, 1); }

  bool reset() {
    release();
    delayMicroseconds(10);
    if (!gpio_get_level(pin_)) return false;  // stuck low: short, or no pull-up resistor
    low();
    delayMicroseconds(500);
    portENTER_CRITICAL(&lock_);
    release();
    delayMicroseconds(70);
    const bool present = !gpio_get_level(pin_);
    portEXIT_CRITICAL(&lock_);
    delayMicroseconds(430);
    return present;
  }

  bool slot(bool bit) {  // writing a 1 is also how a bit is read
    portENTER_CRITICAL(&lock_);
    low();
    delayMicroseconds(bit ? 2 : 65);
    release();
    delayMicroseconds(bit ? 9 : 5);
    const bool value = gpio_get_level(pin_);
    portEXIT_CRITICAL(&lock_);
    delayMicroseconds(bit ? 55 : 5);
    return value;
  }

  void write(uint8_t b) {
    for (int i = 0; i < 8; i++, b >>= 1) slot(b & 1);
  }

  uint8_t readByte() {
    uint8_t b = 0;
    for (int i = 0; i < 8; i++) b |= (uint8_t)slot(true) << i;
    return b;
  }
};
#endif
