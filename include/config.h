#pragma once
#include <Arduino.h>

// Nothing personal goes in this file. Wi-Fi details and settings are entered on the
// device's own setup page and stay on the device.

// Product name: also the setup Wi-Fi name, and http://hotyet.local
#define PRODUCT_NAME "HotYet"
#define PRODUCT_HOST "hotyet"

// Used until you choose another interval on the settings page.
constexpr uint16_t DEFAULT_MINUTES = 10;
constexpr uint16_t MIN_MINUTES = 1;
constexpr uint16_t MAX_MINUTES = 120;

// ---------- Wiring on the roof unit (XIAO ESP32-C5) ----------
constexpr int PIN_SENSOR_POWER = D0;  // red wire, and one end of the 4.7k resistor
constexpr int PIN_SENSOR_DATA  = D1;  // yellow wire, and the other end of the 4.7k
// The C5 measures its own battery, through BAT_VOLT_PIN.

// The board's Boot button. On the home unit, hold it 5 seconds to redo the Wi-Fi setup.
constexpr int PIN_BOOT_BUTTON = 28;

// Below this the roof unit skips the radio and sleeps an hour, to protect the battery.
constexpr uint16_t BATTERY_LOW_MV = 3400;
