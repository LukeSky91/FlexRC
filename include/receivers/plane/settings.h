#pragma once
#include <stddef.h>
#include <stdint.h>

// Settings kept in NVS (Preferences, namespace SETTINGS_NAMESPACE).

void settingsInit();

uint8_t settingsThrottleMode(uint8_t def); // raw ThrottleMode value
void settingsSetThrottleMode(uint8_t mode);

uint8_t settingsDcMin(uint8_t def);
void settingsSetDcMin(uint8_t pct);

uint16_t settingsDcFreq(uint16_t def);
void settingsSetDcFreq(uint16_t hz);

// Small values by key (DC driver options)
uint8_t settingsGetU8(const char *key, uint8_t def);
void settingsSetU8(const char *key, uint8_t v);
uint16_t settingsGetU16(const char *key, uint16_t def);
void settingsSetU16(const char *key, uint16_t v);

bool settingsBleEnabled(bool def);
void settingsSetBleEnabled(bool on);

// Fixed-size blobs; load fails when the stored size differs.
bool settingsLoadBlob(const char *key, void *data, size_t len);
bool settingsSaveBlob(const char *key, const void *data, size_t len);
