#include "receivers/plane/outputs.h"

#include <Arduino.h>

#include "receivers/plane/config.h"
#include "receivers/plane/console_out.h"
#include "receivers/plane/servo_cal.h"
#include "receivers/plane/settings.h"

static const uint8_t SERVO_PINS[SERVO_COUNT] = {PIN_AIL_LEFT, PIN_AIL_RIGHT, PIN_ELEVATOR, PIN_RUDDER};
static const char *const SERVO_NAMES[SERVO_COUNT] = {"lotka L", "lotka P", "wysokosc", "kierunek"};

// Core 2.x needs explicit channels. On the C3, channels 2n and 2n+1 share a timer,
// so the throttle gets channel 4 alone: its frequency can differ (20 kHz in DC mode).
static const uint8_t SERVO_CHANNELS[SERVO_COUNT] = {0, 1, 2, 3};
static const uint8_t THROTTLE_CHANNEL = 4;

static ThrottleMode gThrottleMode = ThrottleMode::Esc;
static uint8_t gThrottlePct = 0;
static uint8_t gDcMinPct = DC_MIN_DUTY_DEF;
static uint16_t gDcFreqHz = DC_PWM_FREQ_HZ;
static uint32_t gThrottleSetAtMs = 0;
static uint16_t gServoUs[SERVO_COUNT];

static bool gSweep[SERVO_COUNT] = {false, false, false, false};
static uint32_t gSweepLastMs = 0;
static int16_t gSweepStep = 20; // logical units per 20 ms: 2 s from min to max

// ---------------------------------------------------------------------------
// LEDC helpers (core 2.x and 3.x)
// ---------------------------------------------------------------------------

static void pwmAttach(uint8_t pin, uint8_t channel, uint32_t freq, uint8_t bits)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    (void)channel;
    ledcDetach(pin);
    ledcAttach(pin, freq, bits);
#else
    ledcSetup(channel, freq, bits);
    ledcAttachPin(pin, channel);
#endif
}

static void pwmWrite(uint8_t pin, uint8_t channel, uint32_t duty)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    (void)channel;
    ledcWrite(pin, duty);
#else
    (void)pin;
    ledcWrite(channel, duty);
#endif
}

static uint32_t dutyFromUs(uint32_t us)
{
    return (us * ((1UL << SERVO_RES_BITS) - 1UL)) / SERVO_PERIOD_US;
}

// ---------------------------------------------------------------------------
// Servos
// ---------------------------------------------------------------------------

void servoWriteUs(uint8_t idx, int32_t us)
{
    if (idx >= SERVO_COUNT)
        return;
    if (us < SERVO_US_HARD_MIN)
        us = SERVO_US_HARD_MIN;
    if (us > SERVO_US_HARD_MAX)
        us = SERVO_US_HARD_MAX;
    gServoUs[idx] = (uint16_t)us;
    pwmWrite(SERVO_PINS[idx], SERVO_CHANNELS[idx], dutyFromUs((uint32_t)us));
}

uint16_t servoUs(uint8_t idx) { return idx < SERVO_COUNT ? gServoUs[idx] : 0; }
const char *servoName(uint8_t idx) { return idx < SERVO_COUNT ? SERVO_NAMES[idx] : "?"; }
uint8_t servoPin(uint8_t idx) { return idx < SERVO_COUNT ? SERVO_PINS[idx] : 0; }
bool servoSweep(uint8_t idx) { return idx < SERVO_COUNT && gSweep[idx]; }

void servoSetSweep(uint8_t idx, bool on)
{
    if (idx < SERVO_COUNT)
        gSweep[idx] = on;
}

static void sweepTick()
{
    const uint32_t now = millis();
    if (now - gSweepLastMs < 20)
        return;
    gSweepLastMs = now;

    // Logical position -1000..1000, mapped through each servo's calibration (min..max).
    static int32_t pos = 0;
    bool any = false;
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        any |= gSweep[i];
    if (!any)
        return;

    pos += gSweepStep;
    if (pos >= 1000 || pos <= -1000)
        gSweepStep = -gSweepStep;
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        if (gSweep[i])
            servoWriteLogical(i, pos);
}

void servoWriteLogical(uint8_t idx, int32_t value)
{
    if (idx < SERVO_COUNT)
        servoWriteUs(idx, servoCalToUs(idx, value));
}

// ---------------------------------------------------------------------------
// Throttle
// ---------------------------------------------------------------------------

// DC driver (HR8833 / DRV8833) state. gThrottlePct is the target, gDcOut the
// ramped value actually applied (ESC mode ignores the ramp).
static bool gDcCurveExp = false; // false: linear, true: quadratic (finer control at low speed)
static uint16_t gDcRampMs = 0;   // ms for 0 -> 100 %, 0 = no ramp
static bool gDcIa2 = false;      // GP10 drives IA2 (nRF24 CE unused)
static bool gDcSlow = false;     // slow decay (needs IA2)
static bool gDcRev = false;      // reverse (needs IA2)
static bool gDcBrake = false;    // both inputs high until the next throttle > 0
static float gDcOut = 0.0f;      // applied throttle %, after the ramp
static uint32_t gDcRampLastMs = 0;
static uint16_t gDcDutyPermille = 0; // last duty on the driven pin, for the page

static const uint8_t IA2_CHANNEL = 5; // shares the timer with channel 4 (same DC frequency)

// Throttle % -> duty fraction 0..1 (0 % = off)
static float dcDuty(float pct)
{
    if (pct <= 0.0f)
        return 0.0f;
    float p = pct / 100.0f;
    if (gDcCurveExp)
        p = p * p;
    const float m = gDcMinPct / 100.0f;
    return m + p * (1.0f - m);
}

static void throttleApply()
{
    const uint32_t maxDuty = (1UL << DC_PWM_RES_BITS) - 1UL;
    if (gThrottleMode == ThrottleMode::Esc)
    {
        const uint32_t us = ESC_US_MIN + ((ESC_US_MAX - ESC_US_MIN) * (uint32_t)gThrottlePct) / 100UL;
        pwmWrite(PIN_THROTTLE, THROTTLE_CHANNEL, dutyFromUs(us));
        if (gDcIa2)
            pwmWrite(PIN_DC_IA2, IA2_CHANNEL, 0);
        return;
    }
    const float d = dcDuty(gDcOut);
    gDcDutyPermille = (uint16_t)(d * 1000.0f + 0.5f);
    const uint32_t on = (uint32_t)(d * maxDuty + 0.5f);
    if (!gDcIa2)
    {
        // IA2 wired to GND: IA1 = PWM, fast decay, one direction only
        pwmWrite(PIN_THROTTLE, THROTTLE_CHANNEL, gDcBrake ? 0 : on);
        return;
    }
    // Two inputs. Truth table (DRV8833/HR8833): 0/0 coast, PWM/0 forward fast decay,
    // 1/PWM(inverted) forward slow decay, 1/1 brake. Reverse swaps the two pins.
    uint32_t drive, other;
    if (gDcBrake)
        drive = other = maxDuty;
    else if (gDcOut <= 0.0f)
        drive = other = 0;
    else if (gDcSlow)
    {
        drive = maxDuty;
        other = maxDuty - on;
    }
    else
    {
        drive = on;
        other = 0;
    }
    const uint32_t ia1 = gDcRev ? other : drive;
    const uint32_t ia2 = gDcRev ? drive : other;
    pwmWrite(PIN_THROTTLE, THROTTLE_CHANNEL, ia1);
    pwmWrite(PIN_DC_IA2, IA2_CHANNEL, ia2);
}

static void ia2Attach()
{
    if (gDcIa2)
        pwmAttach(PIN_DC_IA2, IA2_CHANNEL, gThrottleMode == ThrottleMode::Dc ? gDcFreqHz : SERVO_FREQ_HZ,
                  gThrottleMode == ThrottleMode::Dc ? DC_PWM_RES_BITS : SERVO_RES_BITS);
}

void throttleSetMode(ThrottleMode mode, bool persist)
{
    gThrottlePct = 0;
    gDcOut = 0.0f;
    gDcBrake = false;
    gThrottleMode = mode;
    if (mode == ThrottleMode::Esc)
        pwmAttach(PIN_THROTTLE, THROTTLE_CHANNEL, SERVO_FREQ_HZ, SERVO_RES_BITS);
    else
        pwmAttach(PIN_THROTTLE, THROTTLE_CHANNEL, gDcFreqHz, DC_PWM_RES_BITS);
    ia2Attach();
    throttleApply();
    if (persist)
        settingsSetThrottleMode((uint8_t)mode);
}

void throttleSet(int32_t pct)
{
    if (pct < 0)
        pct = 0;
    if (pct > 100)
        pct = 100;
    gThrottlePct = (uint8_t)pct;
    gThrottleSetAtMs = millis();
    if (pct > 0)
        gDcBrake = false;
    if (gThrottleMode == ThrottleMode::Esc || gDcRampMs == 0)
        gDcOut = gThrottlePct;
    throttleApply();
}

// Ramp: called from outputsTick, non-blocking
static void dcRampTick()
{
    const uint32_t now = millis();
    const uint32_t dt = now - gDcRampLastMs;
    gDcRampLastMs = now;
    if (gThrottleMode != ThrottleMode::Dc || gDcOut == (float)gThrottlePct)
        return;
    if (gDcRampMs == 0)
        gDcOut = gThrottlePct;
    else
    {
        const float step = 100.0f * dt / gDcRampMs;
        if (gDcOut < gThrottlePct)
            gDcOut = min((float)gThrottlePct, gDcOut + step);
        else
            gDcOut = max((float)gThrottlePct, gDcOut - step);
    }
    throttleApply();
}

uint8_t throttlePct() { return gThrottlePct; }
ThrottleMode throttleMode() { return gThrottleMode; }
const char *throttleModeName() { return gThrottleMode == ThrottleMode::Esc ? "esc" : "dc"; }

void throttleSetDcMin(uint8_t pct)
{
    if (pct > DC_MIN_DUTY_MAX)
        pct = DC_MIN_DUTY_MAX;
    gDcMinPct = pct;
    settingsSetDcMin(pct);
    throttleApply();
}

uint8_t throttleDcMin() { return gDcMinPct; }

void throttleSetDcFreq(uint16_t hz)
{
    if (hz < DC_FREQ_MIN_HZ)
        hz = DC_FREQ_MIN_HZ;
    if (hz > DC_FREQ_MAX_HZ)
        hz = DC_FREQ_MAX_HZ;
    gDcFreqHz = hz;
    settingsSetDcFreq(hz);
    throttleSetMode(gThrottleMode, false); // re-attaches LEDC with the new frequency, throttle 0 %
}

uint16_t throttleDcFreq() { return gDcFreqHz; }

void throttleSetDcCurveExp(bool exp)
{
    gDcCurveExp = exp;
    settingsSetU8("dcCurve", exp ? 1 : 0);
    throttleApply();
}
bool throttleDcCurveExp() { return gDcCurveExp; }

void throttleSetDcRamp(uint16_t ms)
{
    if (ms > DC_RAMP_MAX_MS)
        ms = DC_RAMP_MAX_MS;
    gDcRampMs = ms;
    settingsSetU16("dcRamp", ms);
}
uint16_t throttleDcRamp() { return gDcRampMs; }

void throttleSetDcIa2(bool on)
{
    throttleSet(0);
    gDcOut = 0.0f;
    gDcBrake = false;
    if (gDcIa2 && !on)
    {
        // release GP10: plain low output (nRF CE again after a restart)
        pwmWrite(PIN_DC_IA2, IA2_CHANNEL, 0);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
        ledcDetach(PIN_DC_IA2);
#else
        ledcDetachPin(PIN_DC_IA2);
#endif
        pinMode(PIN_DC_IA2, OUTPUT);
        digitalWrite(PIN_DC_IA2, LOW);
    }
    gDcIa2 = on;
    settingsSetU8("dcIa2", on ? 1 : 0);
    if (!on)
    {
        gDcSlow = false;
        gDcRev = false;
    }
    ia2Attach();
    throttleApply();
}
bool throttleDcIa2() { return gDcIa2; }

bool throttleSetDcSlow(bool slow)
{
    if (!gDcIa2)
        return false;
    gDcSlow = slow;
    settingsSetU8("dcSlow", slow ? 1 : 0);
    throttleApply();
    return true;
}
bool throttleDcSlow() { return gDcSlow; }

// Only at 0 % (target and ramped output), so the motor never reverses under power.
bool throttleSetDcRev(bool rev)
{
    if (!gDcIa2 || gThrottlePct != 0 || gDcOut > 0.0f)
        return false;
    gDcRev = rev;
    throttleApply();
    return true;
}
bool throttleDcRev() { return gDcRev; }

bool throttleDcBrake()
{
    if (!gDcIa2 || gThrottleMode != ThrottleMode::Dc)
        return false;
    gThrottlePct = 0;
    gDcOut = 0.0f;
    gDcBrake = true;
    throttleApply();
    return true;
}
bool throttleDcBraking() { return gDcBrake; }
uint8_t throttleDcOutPct() { return (uint8_t)(gDcOut + 0.5f); }
uint16_t throttleDcDutyPermille() { return gThrottleMode == ThrottleMode::Dc ? gDcDutyPermille : 0; }

uint32_t throttleLeftMs()
{
    if (gThrottlePct == 0)
        return 0;
    const uint32_t el = millis() - gThrottleSetAtMs;
    return el < BENCH_THROTTLE_TIMEOUT_MS ? BENCH_THROTTLE_TIMEOUT_MS - el : 0;
}

// ---------------------------------------------------------------------------

void outputsInit()
{
    servoCalInit();
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        pwmAttach(SERVO_PINS[i], SERVO_CHANNELS[i], SERVO_FREQ_HZ, SERVO_RES_BITS);
        servoWriteUs(i, servoCalGet(i).centerUs);
    }
    // Throttle starts at 0 % in the saved mode (default ESC: an ESC sees 1000 us from the first pulse).
    gDcFreqHz = settingsDcFreq(DC_PWM_FREQ_HZ);
    if (gDcFreqHz < DC_FREQ_MIN_HZ || gDcFreqHz > DC_FREQ_MAX_HZ)
        gDcFreqHz = DC_PWM_FREQ_HZ;
    gDcMinPct = settingsDcMin(DC_MIN_DUTY_DEF);
    gDcCurveExp = settingsGetU8("dcCurve", 0) != 0;
    gDcRampMs = settingsGetU16("dcRamp", 0);
    if (gDcRampMs > DC_RAMP_MAX_MS)
        gDcRampMs = 0;
    gDcIa2 = settingsGetU8("dcIa2", 0) != 0;
    gDcSlow = gDcIa2 && settingsGetU8("dcSlow", 0) != 0;
    if (gDcIa2)
    {
        pinMode(PIN_DC_IA2, OUTPUT); // before LEDC: no glitch on the driver input
        digitalWrite(PIN_DC_IA2, LOW);
    }
    if (gDcMinPct > DC_MIN_DUTY_MAX)
        gDcMinPct = DC_MIN_DUTY_DEF;
    const uint8_t saved = settingsThrottleMode((uint8_t)ThrottleMode::Esc);
    throttleSetMode(saved == (uint8_t)ThrottleMode::Dc ? ThrottleMode::Dc : ThrottleMode::Esc, false);
}

void outputsSafe()
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        gSweep[i] = false;
        servoWriteUs(i, servoCalGet(i).centerUs);
    }
    throttleSet(0);
}

void outputsTick()
{
    sweepTick();
    dcRampTick();

    if (gThrottlePct > 0 && millis() - gThrottleSetAtMs > BENCH_THROTTLE_TIMEOUT_MS)
    {
        throttleSet(0);
        Out.println("  gaz automatycznie na 0 % (10 s bez komendy t)");
    }
}
