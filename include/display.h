#pragma once
// 0.96" OLED, 128 x 64, marked GM009605 (SSD1306 chip).
// GND -> GND, VDD -> 3V3, SCK -> D5, SDA -> D4
#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>

class Display {
 public:
  // Returns false if no screen answers. The program carries on without it.
  bool begin() {
    Wire.begin(SDA, SCL);
    for (uint8_t address : {0x3C, 0x3D}) {
      Wire.beginTransmission(address);
      if (Wire.endTransmission() == 0) {
        screen_.setI2CAddress(address * 2);
        found_ = screen_.begin();
        screen_.setContrast(120);
        break;
      }
    }
    return found_;
  }

  // Big text on top, one small line below.
  void show(const char *big, const char *small) {
    if (!found_) return;
    screen_.clearBuffer();
    screen_.setFont(u8g2_font_logisoso32_tf);
    screen_.drawUTF8((128 - screen_.getUTF8Width(big)) / 2, 40, big);
    screen_.setFont(u8g2_font_6x12_tf);
    screen_.drawStr((128 - screen_.getStrWidth(small)) / 2, 61, small);
    screen_.sendBuffer();
  }

  // Up to four lines of ordinary text.
  void lines(const char *a, const char *b, const char *c, const char *d) {
    if (!found_) return;
    screen_.clearBuffer();
    screen_.setFont(u8g2_font_7x13_tf);
    int y = 13;
    for (const char *text : {a, b, c, d}) {
      screen_.drawStr(0, y, text);
      y += 16;
    }
    screen_.sendBuffer();
  }

 private:
  U8G2_SSD1306_128X64_NONAME_F_HW_I2C screen_{U8G2_R0, U8X8_PIN_NONE};
  bool found_ = false;
};
