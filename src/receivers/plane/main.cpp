// FlexRC plane receiver — stage 1: bench test of the breadboard.
//
// No radio control yet. Everything is driven from the USB serial monitor
// (115200, line ending "Newline") or from tools/config/index.html (Web Serial).
// Type "help" for the command list.
//
// Modules (headers in include/receivers/plane/):
//   outputs  - 4 servos + throttle (ESC pulses or DC PWM for HR8833), sweep, bench timeout
//   settings - NVS (throttle mode)
//   battery  - divider on GP0
//   sensors  - I2C scan, MPU-6500/9250/9255, BMP280/BME280
//   radio    - nRF24 presence over SPI
//   ble_link - Bluetooth LE (Nordic UART) for the phone config page
//   console  - serial/BLE commands, JSON for the config page, "#T" telemetry

#include <Arduino.h>

#include "receivers/plane/battery.h"
#include "receivers/plane/ble_link.h"
#include "receivers/plane/config.h"
#include "receivers/plane/console.h"
#include "receivers/plane/outputs.h"
#include "receivers/plane/radio.h"
#include "receivers/plane/sensors.h"
#include "receivers/plane/settings.h"

void setup()
{
    settingsInit();
    // Outputs first: servos centred and throttle at 0 % before anything else.
    outputsInit();

    Serial.begin(SERIAL_BAUD);
    const uint32_t start = millis();
    while (!Serial && millis() - start < 2000)
        delay(10);

    batteryInit();
    sensorsInit();
    radioInit();
    bleLinkInit();

    consolePrintHelp();
    Serial.println(F("--- autotest ---"));
    sensorsScan();
    radioCheck();
    Serial.printf("  bateria: %lu mV\n", (unsigned long)batteryMv());
    consolePrintStat();
}

void loop()
{
    consoleTick();
    outputsTick();
    bleLinkTick();
}
