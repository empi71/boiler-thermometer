#pragma once
#include <stdint.h>

// The radio messages. Keep both units on the same version.
constexpr uint32_t MAGIC_READING = 0xB0113202;
constexpr uint32_t MAGIC_HELLO   = 0xB0113203;
constexpr uint32_t MAGIC_REPLY   = 0xB0113204;

// Roof to home, at every wake-up.
struct __attribute__((packed)) BoilerMessage {
  uint32_t magic;
  uint32_t count;        // goes up by one per wake-up; gaps mean lost messages
  int16_t  centiDegrees; // 6250 = 62.50 C
  uint16_t batteryMv;    // 0 = no battery reading
  uint8_t  sensorOk;     // 0 = probe missing or wiring fault
};

// Roof to everyone, while it looks for a home unit.
struct __attribute__((packed)) HelloMessage {
  uint32_t magic;
};

// Home to roof, answering either of the above.
struct __attribute__((packed)) ReplyMessage {
  uint32_t magic;
  uint16_t minutes;      // how long to sleep between readings
};
