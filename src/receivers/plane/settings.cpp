#include "receivers/plane/settings.h"

#include <Preferences.h>

#include "receivers/plane/config.h"

static Preferences gPrefs;

void settingsInit()
{
    gPrefs.begin(SETTINGS_NAMESPACE, false);
}

uint8_t settingsThrottleMode(uint8_t def)
{
    return gPrefs.getUChar("thrMode", def);
}

void settingsSetThrottleMode(uint8_t mode)
{
    gPrefs.putUChar("thrMode", mode);
}

uint8_t settingsDcMin(uint8_t def)
{
    return gPrefs.getUChar("dcMin", def);
}

void settingsSetDcMin(uint8_t pct)
{
    gPrefs.putUChar("dcMin", pct);
}

uint16_t settingsDcFreq(uint16_t def)
{
    return gPrefs.getUShort("dcFreq", def);
}

void settingsSetDcFreq(uint16_t hz)
{
    gPrefs.putUShort("dcFreq", hz);
}

uint8_t settingsGetU8(const char *key, uint8_t def) { return gPrefs.getUChar(key, def); }
void settingsSetU8(const char *key, uint8_t v) { gPrefs.putUChar(key, v); }
uint16_t settingsGetU16(const char *key, uint16_t def) { return gPrefs.getUShort(key, def); }
void settingsSetU16(const char *key, uint16_t v) { gPrefs.putUShort(key, v); }

bool settingsBleEnabled(bool def)
{
    return gPrefs.getBool("ble", def);
}

void settingsSetBleEnabled(bool on)
{
    gPrefs.putBool("ble", on);
}

bool settingsLoadBlob(const char *key, void *data, size_t len)
{
    if (!gPrefs.isKey(key) || gPrefs.getBytesLength(key) != len)
        return false;
    return gPrefs.getBytes(key, data, len) == len;
}

bool settingsSaveBlob(const char *key, const void *data, size_t len)
{
    return gPrefs.putBytes(key, data, len) == len;
}
