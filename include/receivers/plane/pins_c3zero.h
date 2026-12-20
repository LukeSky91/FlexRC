#pragma once

// Waveshare ESP32-C3-Zero — breadboard receiver (winter bench).
// All 13 usable GPIOs are taken (GPIO18/19 = native USB).
// Source: plan "FlexRC: plan elektroniki samolotu", table "Piny: ESP32-C3-Zero".

// ===== Analog =====
#define PIN_BATTERY 0 // ADC1_CH0, divider 100k (top) / 27k (bottom)

// ===== Outputs (PWM) =====
#define PIN_THROTTLE 1     // ESC signal or HR8833 IA1 (IA2 = GND)
#define PIN_AIL_RIGHT 3    // aileron right
#define PIN_ELEVATOR 4     // elevator
#define PIN_RUDDER 5       // rudder
#define PIN_AIL_LEFT 20    // aileron left (UART0 RX, free: Serial = USB CDC)

// ===== nRF24 (SPI) =====
#define PIN_NRF_MISO 2  // strapping pin: 10k pull-up to 3V3 required
#define PIN_NRF_SCK 6
#define PIN_NRF_MOSI 7
#define PIN_NRF_CE 10   // onboard WS2812 shares this pin (stays dark)
#define PIN_DC_IA2 PIN_NRF_CE // optional (dcia2 on): HR8833 IA2 instead of nRF CE, bench tests only
#define PIN_NRF_CSN 21  // UART0 TX toggles at reset, harmless for CSN

// ===== I2C (MPU-6500, BMP280) =====
#define PIN_I2C_SDA 8 // strapping pin, held high by I2C pull-ups
#define PIN_I2C_SCL 9 // BOOT pin, held high by I2C pull-ups
