#pragma once
#include <stdint.h>

#include "receivers/plane/pins.h"

#define SERIAL_BAUD 115200

// ===== Firmware identity (reported by "info") =====
#define FW_NAME "rx_plane"
#define FW_VERSION "0.8"
#if defined(RX_PLANE_BOARD_C3ZERO)
#define FW_BOARD "c3zero"
#else
#define FW_BOARD "unknown"
#endif

// ===== Servo / ESC pulses =====
#define SERVO_FREQ_HZ 50
#define SERVO_RES_BITS 14
#define SERVO_PERIOD_US 20000UL
#define SERVO_US_HARD_MIN 500  // absolute clamp for any servo pulse
#define SERVO_US_HARD_MAX 2500 // absolute clamp for any servo pulse
// Default calibration (per servo, changed with "cal", saved with "calsave")
#define SERVO_CAL_DEF_MIN_US 1000
#define SERVO_CAL_DEF_CENTER_US 1500
#define SERVO_CAL_DEF_MAX_US 2000
#define SERVO_CAL_DEF_REVERSE false
#define ESC_US_MIN 1000    // throttle 0 %
#define ESC_US_MAX 2000    // throttle 100 %

// ===== DC motor through HR8833 (bench only) =====
#define DC_PWM_FREQ_HZ 20000
#define DC_PWM_RES_BITS 10
// DC mode: motor start. 0 % = off, 1..100 % -> DC_MIN..100 % duty (command dcmin, NVS)
#define DC_MIN_DUTY_DEF 50
#define DC_MIN_DUTY_MAX 90
// DC PWM frequency (command dcfreq, NVS). Lower (1-2 kHz) often starts a motor at less duty with HR8833 fast decay.
#define DC_FREQ_MIN_HZ 500
#define DC_FREQ_MAX_HZ 20000
#define DC_RAMP_MAX_MS 2000 // dcramp: ms for 0 -> 100 %

// Bench safety: throttle above 0 % drops back to 0 % after this time
// unless a new throttle command arrives.
#define BENCH_THROTTLE_TIMEOUT_MS 10000UL

// ===== Battery divider =====
#define BATTERY_R_TOP_OHM 100000UL
#define BATTERY_R_BOTTOM_OHM 27000UL
#define BATTERY_AVG_SAMPLES 8

// ===== Data for the web page =====
#define TELEMETRY_PERIOD_MS 100 // "#T" lines ("tel 1", old dashboard format)
#define STREAM_PERIOD_MS 200    // {"t":"st"} lines ("stream on", tools/config/index.html)

// ===== Settings in NVS =====
#define SETTINGS_NAMESPACE "rxplane"

// ===== Gyro zeroing ("gcal") =====
#define GYRO_CAL_SAMPLES 500
#define GYRO_CAL_PERIOD_MS 2
#define GYRO_CAL_MAX_SPREAD_DPS 3.0f // max-min per axis, more = board moved
#define GYRO_CAL_MAX_ACC_DEV_G 0.1f  // |a| must stay within 1 g +- this

// ===== I2C =====
#define I2C_CLOCK_HZ 400000

// Bluetooth LE config link (Nordic UART Service), see ble_link.h
#define BLE_DEVICE_NAME "FlexRC-RX"
#define BLE_OUT_BUFFER 4096     // console output waiting for BLE, bytes
#define BLE_SEND_PERIOD_MS 8    // one notification (max MTU-3 bytes) per period
#define BLE_STREAM_MIN_FREE 700 // stream/telemetry line skipped on BLE below this free space
