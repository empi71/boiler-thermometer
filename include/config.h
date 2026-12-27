#pragma once
#include <Arduino.h>

// ---------- Change these ----------
// How often the roof unit measures.
constexpr uint32_t MEASURE_EVERY_MINUTES = 10;

// Your home Wi-Fi: its 2.4 GHz network. Only the home unit uses it.
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASS "your-wifi-password"

// Flash the home unit first: it prints this address in the serial monitor.
constexpr uint8_t HOME_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// ---------- Wiring on the roof unit (XIAO ESP32-C5) ----------
constexpr int PIN_SENSOR_POWER = D0;  // red wire, and one end of the 4.7k resistor
constexpr int PIN_SENSOR_DATA  = D1;  // yellow wire, and the other end of the 4.7k
// The C5 measures its own battery, through BAT_VOLT_PIN. No extra resistors needed.

// Below this the roof unit skips the radio and sleeps an hour, to protect the battery.
constexpr uint16_t BATTERY_LOW_MV = 3400;
