#include "receivers/plane/servo_cal.h"

#include "receivers/plane/config.h"
#include "receivers/plane/outputs.h"
#include "receivers/plane/settings.h"

static const uint16_t CAL_VERSION = 1;

struct CalBlob
{
    uint16_t version;
    ServoCal servo[SERVO_COUNT];
};

static CalBlob gCal;
static bool gSaved = true;

static ServoCal defaultCal()
{
    return ServoCal{SERVO_CAL_DEF_MIN_US, SERVO_CAL_DEF_CENTER_US, SERVO_CAL_DEF_MAX_US, SERVO_CAL_DEF_REVERSE};
}

static bool valid(const ServoCal &c)
{
    return c.minUs >= SERVO_US_HARD_MIN && c.minUs < c.centerUs && c.centerUs < c.maxUs && c.maxUs <= SERVO_US_HARD_MAX;
}

void servoCalReset()
{
    gCal.version = CAL_VERSION;
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        gCal.servo[i] = defaultCal();
    gSaved = false;
}

void servoCalInit()
{
    CalBlob b;
    bool ok = settingsLoadBlob("servoCal", &b, sizeof(b)) && b.version == CAL_VERSION;
    for (uint8_t i = 0; ok && i < SERVO_COUNT; ++i)
        ok = valid(b.servo[i]);
    if (ok)
    {
        gCal = b;
        gSaved = true;
    }
    else
    {
        servoCalReset();
        gSaved = true; // nothing to save: defaults are what a fresh NVS gives
    }
}

const ServoCal &servoCalGet(uint8_t idx)
{
    return gCal.servo[idx < SERVO_COUNT ? idx : 0];
}

bool servoCalSet(uint8_t idx, const ServoCal &cal)
{
    if (idx >= SERVO_COUNT || !valid(cal))
        return false;
    gCal.servo[idx] = cal;
    gSaved = false;
    return true;
}

bool servoCalSave()
{
    gCal.version = CAL_VERSION;
    if (!settingsSaveBlob("servoCal", &gCal, sizeof(gCal)))
        return false;
    gSaved = true;
    return true;
}

bool servoCalSaved()
{
    return gSaved;
}

uint16_t servoCalToUs(uint8_t idx, int32_t value)
{
    const ServoCal &c = servoCalGet(idx);
    if (value > 1000)
        value = 1000;
    if (value < -1000)
        value = -1000;
    if (c.reverse)
        value = -value;
    if (value >= 0)
        return (uint16_t)(c.centerUs + ((int32_t)(c.maxUs - c.centerUs) * value) / 1000);
    return (uint16_t)(c.centerUs - ((int32_t)(c.centerUs - c.minUs) * -value) / 1000);
}

void servoCalJson(String &out)
{
    out += '[';
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        const ServoCal &c = gCal.servo[i];
        char item[64];
        snprintf(item, sizeof(item), "%s{\"min\":%u,\"ctr\":%u,\"max\":%u,\"rev\":%u}", i ? "," : "",
                 c.minUs, c.centerUs, c.maxUs, c.reverse ? 1u : 0u);
        out += item;
    }
    out += ']';
}
