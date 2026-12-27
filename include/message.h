#pragma once
#include <stdint.h>

// What the roof unit sends. Keep both units on the same version.
constexpr uint32_t MESSAGE_MAGIC = 0xB0113201;

struct __attribute__((packed)) BoilerMessage {
  uint32_t magic;
  uint32_t count;        // goes up by one per wake-up; gaps mean lost messages
  int16_t  centiDegrees; // 6250 = 62.50 C
  uint16_t batteryMv;    // 0 = no battery reading
  uint8_t  sensorOk;     // 0 = probe missing or wiring fault
};
