#pragma once
#include <stdint.h>

#define ROLE_RECEIVER 1

// NRF24L01 pin mapping (Arduino Mega 2560)
#define NRF24_CSN_PIN 8
#define NRF24_CE_PIN 7
#define NRF24_SCK_PIN 52
#define NRF24_MOSI_PIN 51
#define NRF24_MISO_PIN 50
#define NRF_CHANNEL 76
#define NRF_PA_LEVEL 0 // RF24_PA_MIN (range: 0=MIN .. 3=MAX)
static const uint8_t NRF_ADDR[5] = {'R', 'C', '0', '0', '1'};
#define NRF_ENABLED 1

#define BATTERY_PIN A1
#define BATTERY_READ_INTERVAL_MS 200
#define BATTERY_AVG_SAMPLES 8
#define BATTERY_ADC_REF_MV 5000UL
#define BATTERY_DIVIDER_R_TOP_OHM 100000UL
#define BATTERY_DIVIDER_R_BOTTOM_OHM 100000UL
#define BATTERY_CELL_EMPTY_MV 3300U
#define BATTERY_CELL_FULL_MV 4200U

// Kierunek (os RX) - nadal dioda PWM
#define STEERING_PWM_PIN 10

// Gaz (os LY) - silnik DC przez modul L298N (kanal A)
#define MOTOR_ENA_PIN 9    // PWM -> ENA (zworka ENA zdjeta)
#define MOTOR_IN1_PIN 4    // kierunek
#define MOTOR_IN2_PIN 5    // kierunek
#define MOTOR_DEADZONE 8   // |LY| <= tej wartosci -> silnik stoi
#define MOTOR_PWM_MIN 70   // min. wypelnienie (0..255), ponizej silnik zwykle buczy i stoi
#define MOTOR_PWM_MAX 255
#define MOTOR_INVERT 0     // 1 = zamien przod/tyl bez przekladania kabli

// Brak ramki dluzej niz tyle -> silnik stop, dioda kierunku zgaszona
#define RX_FAILSAFE_MS 300

#define SERIAL_ENABLED 1
#define SERIAL_BAUD 115200
