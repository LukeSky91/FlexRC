#pragma once
#include <stdint.h>

#include "receivers/plane/pins.h"

#define SERIAL_BAUD 115200

// ===== Servo / ESC pulses =====
#define SERVO_FREQ_HZ 50
#define SERVO_RES_BITS 14
#define SERVO_PERIOD_US 20000UL
#define SERVO_US_MIN 900   // hard clamp
#define SERVO_US_MAX 2100  // hard clamp
#define SERVO_US_CENTER 1500
#define ESC_US_MIN 1000    // throttle 0 %
#define ESC_US_MAX 2000    // throttle 100 %

// ===== DC motor through HR8833 (bench only) =====
#define DC_PWM_FREQ_HZ 20000
#define DC_PWM_RES_BITS 10

// Bench safety: throttle above 0 % drops back to 0 % after this time
// unless a new throttle command arrives.
#define BENCH_THROTTLE_TIMEOUT_MS 10000UL

// ===== Battery divider =====
#define BATTERY_R_TOP_OHM 100000UL
#define BATTERY_R_BOTTOM_OHM 27000UL
#define BATTERY_AVG_SAMPLES 8

// ===== I2C =====
#define I2C_CLOCK_HZ 400000
