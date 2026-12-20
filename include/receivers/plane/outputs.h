#pragma once
#include <stdint.h>

// PWM outputs (LEDC): 4 servos + throttle (ESC pulses or DC PWM for HR8833).

enum Output : uint8_t
{
    OUT_AIL_LEFT = 0,
    OUT_AIL_RIGHT,
    OUT_ELEVATOR,
    OUT_RUDDER,
    SERVO_COUNT
};

enum class ThrottleMode : uint8_t
{
    Esc,
    Dc
};

// Loads the servo calibration, servos to their calibrated centre,
// throttle 0 % in the mode saved in NVS (default ESC).
// Call settingsInit() first.
void outputsInit();
// Sweep stops, servos to their calibrated centre, throttle 0 %.
void outputsSafe();
// Sweep step + bench throttle timeout. Call every loop.
void outputsTick();

// Raw pulse, clamped only to SERVO_US_HARD_MIN..MAX (bench / calibration).
void servoWriteUs(uint8_t idx, int32_t us);
// Logical value -1000..1000 through the servo's calibration (servo_cal.h).
// The only path for real control (mixer / radio).
void servoWriteLogical(uint8_t idx, int32_t value);
uint16_t servoUs(uint8_t idx);
const char *servoName(uint8_t idx);
uint8_t servoPin(uint8_t idx);
void servoSetSweep(uint8_t idx, bool on);
bool servoSweep(uint8_t idx);

void throttleSet(int32_t pct); // 0..100, restarts the bench timeout
uint8_t throttlePct();
// DC mode only: duty at 1 % (motor start), 0..DC_MIN_DUTY_MAX, saved in NVS
void throttleSetDcMin(uint8_t pct);
uint8_t throttleDcMin();
// DC mode PWM frequency, DC_FREQ_MIN_HZ..DC_FREQ_MAX_HZ, saved in NVS; changing it zeroes the throttle
void throttleSetDcFreq(uint16_t hz);
uint16_t throttleDcFreq();
// DC driver options (all saved in NVS except direction and brake)
void throttleSetDcCurveExp(bool exp); // quadratic curve: finer control at low speed
bool throttleDcCurveExp();
void throttleSetDcRamp(uint16_t ms);  // 0 -> 100 % time, 0 = none
uint16_t throttleDcRamp();
void throttleSetDcIa2(bool on);       // GP10 = IA2 (nRF24 CE unused), throttle 0 %
bool throttleDcIa2();
bool throttleSetDcSlow(bool slow);    // slow decay, needs IA2
bool throttleDcSlow();
bool throttleSetDcRev(bool rev);      // only at 0 %, needs IA2
bool throttleDcRev();
bool throttleDcBrake();               // both inputs high, needs IA2; ends with the next t > 0
bool throttleDcBraking();
uint8_t throttleDcOutPct();           // ramped throttle %
uint16_t throttleDcDutyPermille();    // applied duty, 0..1000
// Changing the mode zeroes the throttle. persist = save to NVS.
void throttleSetMode(ThrottleMode mode, bool persist = true);
ThrottleMode throttleMode();
const char *throttleModeName(); // "esc" / "dc"
uint32_t throttleLeftMs();      // time until the bench timeout, 0 at 0 %
