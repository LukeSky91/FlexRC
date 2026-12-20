#include "receivers/plane/battery.h"

#include <Arduino.h>

#include "receivers/plane/config.h"

void batteryInit()
{
    analogSetPinAttenuation(PIN_BATTERY, ADC_11db);
}

uint32_t batteryMv()
{
    uint32_t sum = 0;
    for (uint8_t i = 0; i < BATTERY_AVG_SAMPLES; ++i)
        sum += analogReadMilliVolts(PIN_BATTERY);
    const uint32_t adcMv = sum / BATTERY_AVG_SAMPLES;
    return (adcMv * (BATTERY_R_TOP_OHM + BATTERY_R_BOTTOM_OHM)) / BATTERY_R_BOTTOM_OHM;
}
