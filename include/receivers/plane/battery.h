#pragma once
#include <stdint.h>

// Battery voltage from the divider on PIN_BATTERY.

void batteryInit();
uint32_t batteryMv(); // pack voltage, averaged over BATTERY_AVG_SAMPLES
