#pragma once
// HUB75 pin map for the Waveshare ESP32-S3-RGB-Matrix.
//
// Source: Waveshare's official demo
//   repo:   https://github.com/waveshareteam/ESP32-S3-RGB-Matrix
//   commit: 6e92fbe4f982d078150fa901fcc48e3f19b59313
//   file:   example/arduino_v3.3.7/01_SimpleTestShapes/platforms/esp32s3/esp32s3-default-pins.hpp
//
// The same demo configures the library as:
//   mxconfig.gpio.e   = 9;
//   mxconfig.clkphase = false;
//   mxconfig.driver   = HUB75_I2S_CFG::FM6126A;
//   dma_display->setBrightness8(90);
// (display.cpp reproduces these settings.)
#include <stdint.h>

constexpr int8_t PIN_HUB75_R1  = 4;
constexpr int8_t PIN_HUB75_G1  = 5;
constexpr int8_t PIN_HUB75_B1  = 6;
constexpr int8_t PIN_HUB75_R2  = 7;
constexpr int8_t PIN_HUB75_G2  = 15;
constexpr int8_t PIN_HUB75_B2  = 16;
constexpr int8_t PIN_HUB75_A   = 18;
constexpr int8_t PIN_HUB75_B   = 8;
constexpr int8_t PIN_HUB75_C   = 3;
constexpr int8_t PIN_HUB75_D   = 42;
constexpr int8_t PIN_HUB75_E   = 9;   // unused by our 1/16-scan panel; set because Waveshare's demo sets it
constexpr int8_t PIN_HUB75_LAT = 40;
constexpr int8_t PIN_HUB75_OE  = 2;
constexpr int8_t PIN_HUB75_CLK = 41;

// BOOT button: GPIO0 (standard ESP32-S3 strapping pin). Active low. Hold 5 s = erase WiFi (main.cpp).
constexpr int8_t PIN_BOOT_BUTTON = 0;
