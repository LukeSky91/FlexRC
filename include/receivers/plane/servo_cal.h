#pragma once
#include <Arduino.h>

// Per-servo calibration: pulse range used for control and its direction.
// Kept in RAM until servoCalSave() writes it to NVS.

struct ServoCal
{
    uint16_t minUs;
    uint16_t centerUs;
    uint16_t maxUs;
    bool reverse;
};

void servoCalInit(); // loads from NVS, falls back to defaults (wrong version / invalid)
const ServoCal &servoCalGet(uint8_t idx);
// Validates SERVO_US_HARD_MIN <= min < center < max <= SERVO_US_HARD_MAX.
bool servoCalSet(uint8_t idx, const ServoCal &cal);
void servoCalReset(); // defaults for all servos (RAM only)
bool servoCalSave();  // writes all servos to NVS
bool servoCalSaved(); // RAM equals NVS

// Logical value -1000..1000 -> pulse in us: reverse flips the sign,
// 0 = center, + interpolates center->max, - interpolates center->min.
uint16_t servoCalToUs(uint8_t idx, int32_t value);

// [{"min":1000,"ctr":1500,"max":2000,"rev":0},...]
void servoCalJson(String &out);
