// FlexRC plane receiver — stage 1: bench test of the breadboard.
//
// No radio control yet. Everything is driven from the USB serial monitor
// (115200, line ending "Newline"). Type "help" for the command list.
//
// Checks covered:
//   - 4 servo outputs + throttle output (ESC pulses or DC PWM for HR8833)
//   - I2C scan with MPU-6500/9250 and BMP280/BME280 identification
//   - nRF24 presence over SPI
//   - battery divider reading
//
// Machine interface for the config page (tools/config/index.html):
//   info          -> {"t":"info",...}
//   json          -> one {"t":"st",...} status line
//   stream on|off -> status line every 200 ms
// Lines starting with '{' are JSON for the page; everything else is for humans.

#include <Arduino.h>
#include <Preferences.h>
#include <RF24.h>
#include <SPI.h>
#include <Wire.h>

#include "receivers/plane/config.h"

#define FW_NAME "rx_plane"
#define FW_VERSION "0.2"
#if defined(RX_PLANE_BOARD_C3ZERO)
#define FW_BOARD "c3zero"
#else
#define FW_BOARD "unknown"
#endif

static Preferences gPrefs; // NVS namespace "rxplane"

// ---------------------------------------------------------------------------
// PWM outputs (LEDC)
// ---------------------------------------------------------------------------

enum Output : uint8_t
{
    OUT_AIL_LEFT = 0,
    OUT_AIL_RIGHT,
    OUT_ELEVATOR,
    OUT_RUDDER,
    SERVO_COUNT
};

static const uint8_t SERVO_PINS[SERVO_COUNT] = {PIN_AIL_LEFT, PIN_AIL_RIGHT, PIN_ELEVATOR, PIN_RUDDER};
static const char *const SERVO_NAMES[SERVO_COUNT] = {"lotka L", "lotka P", "wysokosc", "kierunek"};

// Core 2.x needs explicit channels. On the C3, channels 2n and 2n+1 share a timer,
// so the throttle gets channel 4 alone: its frequency can differ (20 kHz in DC mode).
static const uint8_t SERVO_CHANNELS[SERVO_COUNT] = {0, 1, 2, 3};
static const uint8_t THROTTLE_CHANNEL = 4;

enum class ThrottleMode : uint8_t
{
    Esc,
    Dc
};

static ThrottleMode gThrottleMode = ThrottleMode::Esc;
static uint8_t gThrottlePct = 0;
static uint32_t gThrottleSetAtMs = 0;
static uint16_t gServoUs[SERVO_COUNT];

static bool gSweep[SERVO_COUNT] = {false, false, false, false};
static uint32_t gSweepLastMs = 0;
static int16_t gSweepStepUs = 10;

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

static void servoWriteUs(uint8_t idx, int32_t us)
{
    if (us < SERVO_US_MIN)
        us = SERVO_US_MIN;
    if (us > SERVO_US_MAX)
        us = SERVO_US_MAX;
    gServoUs[idx] = (uint16_t)us;
    pwmWrite(SERVO_PINS[idx], SERVO_CHANNELS[idx], dutyFromUs((uint32_t)us));
}

static void throttleApply()
{
    if (gThrottleMode == ThrottleMode::Esc)
    {
        const uint32_t us = ESC_US_MIN + ((ESC_US_MAX - ESC_US_MIN) * (uint32_t)gThrottlePct) / 100UL;
        pwmWrite(PIN_THROTTLE, THROTTLE_CHANNEL, dutyFromUs(us));
    }
    else
    {
        const uint32_t maxDuty = (1UL << DC_PWM_RES_BITS) - 1UL;
        pwmWrite(PIN_THROTTLE, THROTTLE_CHANNEL, (maxDuty * (uint32_t)gThrottlePct) / 100UL);
    }
}

static void throttleSetMode(ThrottleMode mode, bool persist = true)
{
    gThrottlePct = 0;
    gThrottleMode = mode;
    if (persist)
        gPrefs.putUChar("thrMode", (uint8_t)mode);
    if (mode == ThrottleMode::Esc)
        pwmAttach(PIN_THROTTLE, THROTTLE_CHANNEL, SERVO_FREQ_HZ, SERVO_RES_BITS);
    else
        pwmAttach(PIN_THROTTLE, THROTTLE_CHANNEL, DC_PWM_FREQ_HZ, DC_PWM_RES_BITS);
    throttleApply();
}

static void throttleSet(int32_t pct)
{
    if (pct < 0)
        pct = 0;
    if (pct > 100)
        pct = 100;
    gThrottlePct = (uint8_t)pct;
    gThrottleSetAtMs = millis();
    throttleApply();
}

static void outputsInit()
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        pwmAttach(SERVO_PINS[i], SERVO_CHANNELS[i], SERVO_FREQ_HZ, SERVO_RES_BITS);
        servoWriteUs(i, SERVO_US_CENTER);
    }
    // Throttle starts at 0 % in the saved mode (default ESC: an ESC sees 1000 us from the first pulse).
    const uint8_t saved = gPrefs.getUChar("thrMode", (uint8_t)ThrottleMode::Esc);
    throttleSetMode(saved == (uint8_t)ThrottleMode::Dc ? ThrottleMode::Dc : ThrottleMode::Esc, false);
}

static void outputsSafe()
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        gSweep[i] = false;
        servoWriteUs(i, SERVO_US_CENTER);
    }
    throttleSet(0);
}

static void sweepTick()
{
    const uint32_t now = millis();
    if (now - gSweepLastMs < 20)
        return;
    gSweepLastMs = now;

    static int32_t pos = SERVO_US_CENTER;
    bool any = false;
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        any |= gSweep[i];
    if (!any)
        return;

    pos += gSweepStepUs;
    if (pos >= ESC_US_MAX || pos <= ESC_US_MIN)
        gSweepStepUs = -gSweepStepUs;
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        if (gSweep[i])
            servoWriteUs(i, pos);
}

// ---------------------------------------------------------------------------
// Checks: I2C, nRF24, battery
// ---------------------------------------------------------------------------

static RF24 gRadio(PIN_NRF_CE, PIN_NRF_CSN);

// Results of the last checks, reported to the config page.
static String gI2cJson = "[]"; // e.g. [{"a":"0x68","n":"MPU-9255"}]
static bool gNrfOk = false;
static bool gStream = false;
static uint32_t gStreamLastMs = 0;

static int readReg(uint8_t addr, uint8_t reg)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0)
        return -1;
    if (Wire.requestFrom(addr, (uint8_t)1) != 1)
        return -1;
    return Wire.read();
}

static void i2cScan()
{
    uint8_t found = 0;
    String json = "[";
    for (uint8_t addr = 1; addr < 127; ++addr)
    {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() != 0)
            continue;
        ++found;
        const char *name = "?";
        Serial.printf("  0x%02X", addr);
        if (addr == 0x68 || addr == 0x69)
        {
            const int who = readReg(addr, 0x75);
            name = (who == 0x70) ? "MPU-6500" : (who == 0x71) ? "MPU-9250" : (who == 0x73) ? "MPU-9255" : (who == 0x68) ? "MPU-6050" : "MPU?";
            Serial.printf("  WHO_AM_I=0x%02X -> %s", who, name);
        }
        else if (addr == 0x76 || addr == 0x77)
        {
            const int id = readReg(addr, 0xD0);
            name = (id == 0x58) ? "BMP280" : (id == 0x60) ? "BME280" : "BMP?";
            Serial.printf("  chip_id=0x%02X -> %s", id, name);
        }
        Serial.println();
        char item[40];
        snprintf(item, sizeof(item), "%s{\"a\":\"0x%02X\",\"n\":\"%s\"}", found > 1 ? "," : "", addr, name);
        json += item;
    }
    json += "]";
    gI2cJson = json;
    if (!found)
        Serial.println("  brak urzadzen I2C (sprawdz zasilanie 3V3, SDA=GP8, SCL=GP9, pull-upy)");
}

static void nrfCheck()
{
    const bool begun = gRadio.begin(&SPI);
    const bool connected = begun && gRadio.isChipConnected();
    gNrfOk = connected;
    Serial.printf("  nRF24: %s\n", connected ? "OK, odpowiada po SPI" : "BRAK odpowiedzi (sprawdz 3V3, 100 uF, CE/CSN/SCK/MOSI/MISO)");
    if (connected)
        Serial.printf("  wariant: %s\n", gRadio.isPVariant() ? "nRF24L01+" : "nRF24L01 (bez +)");
}

static uint32_t batteryMv()
{
    uint32_t sum = 0;
    for (uint8_t i = 0; i < BATTERY_AVG_SAMPLES; ++i)
        sum += analogReadMilliVolts(PIN_BATTERY);
    const uint32_t adcMv = sum / BATTERY_AVG_SAMPLES;
    return (adcMv * (BATTERY_R_TOP_OHM + BATTERY_R_BOTTOM_OHM)) / BATTERY_R_BOTTOM_OHM;
}

// ---------------------------------------------------------------------------
// JSON lines for the config page
// ---------------------------------------------------------------------------

static void printInfoJson()
{
    Serial.printf("{\"t\":\"info\",\"dev\":\"%s\",\"fw\":\"%s\",\"board\":\"%s\",\"servos\":[", FW_NAME, FW_VERSION, FW_BOARD);
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        Serial.printf("%s{\"n\":\"%s\",\"pin\":%u}", i ? "," : "", SERVO_NAMES[i], SERVO_PINS[i]);
    Serial.printf("],\"thrPin\":%u,\"thrTimeoutMs\":%lu}\n", PIN_THROTTLE, (unsigned long)BENCH_THROTTLE_TIMEOUT_MS);
}

static uint32_t batteryMv();

static void printStatusJson()
{
    Serial.print("{\"t\":\"st\",\"ms\":");
    Serial.print(millis());
    Serial.print(",\"servo\":[");
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        Serial.printf("%s%u", i ? "," : "", gServoUs[i]);
    Serial.print("],\"sweep\":[");
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        Serial.printf("%s%u", i ? "," : "", gSweep[i] ? 1 : 0);
    Serial.printf("],\"thr\":%u,\"mode\":\"%s\",\"bat\":%lu,\"nrf\":%s,\"i2c\":",
                  gThrottlePct, gThrottleMode == ThrottleMode::Esc ? "esc" : "dc",
                  (unsigned long)batteryMv(), gNrfOk ? "true" : "false");
    Serial.print(gI2cJson);
    Serial.println("}");
}

// ---------------------------------------------------------------------------
// Serial commands
// ---------------------------------------------------------------------------

static void printHelp()
{
    Serial.println(F("FlexRC odbiornik samolotu - etap 1 (test stykowki)"));
    Serial.println(F("  help              ta lista"));
    Serial.println(F("  stat              stan wyjsc"));
    Serial.println(F("  s <0-3> <us>      serwo 0=lotka L 1=lotka P 2=wysokosc 3=kierunek, 900-2100 us"));
    Serial.println(F("  sweep <0-3|all>   ruch tam i z powrotem 1000-2000 us (stop: c)"));
    Serial.println(F("  c                 wszystko na srodek, gaz 0 %"));
    Serial.println(F("  mode esc|dc       tryb wyjscia gazu (zmiana zeruje gaz)"));
    Serial.println(F("  t <0-100>         gaz w %, sam wraca do 0 po 10 s"));
    Serial.println(F("  i2c               skan I2C (MPU, BMP)"));
    Serial.println(F("  nrf               test nRF24 po SPI"));
    Serial.println(F("  bat               napiecie z dzielnika"));
    Serial.println(F("  info | json | stream on|off   dane dla strony (JSON)"));
}

static void printStat()
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        Serial.printf("  serwo %u (%s, GP%u): %u us%s\n", i, SERVO_NAMES[i], SERVO_PINS[i], gServoUs[i], gSweep[i] ? " [sweep]" : "");
    Serial.printf("  gaz (GP%u): %u %%, tryb %s\n", PIN_THROTTLE, gThrottlePct, gThrottleMode == ThrottleMode::Esc ? "ESC" : "DC");
}

static void handleLine(char *line)
{
    char *cmd = strtok(line, " \t");
    if (!cmd)
        return;
    char *a1 = strtok(nullptr, " \t");
    char *a2 = strtok(nullptr, " \t");

    if (!strcmp(cmd, "help"))
        printHelp();
    else if (!strcmp(cmd, "stat"))
        printStat();
    else if (!strcmp(cmd, "c"))
    {
        outputsSafe();
        Serial.println("  srodek, gaz 0 %");
    }
    else if (!strcmp(cmd, "s") && a1 && a2)
    {
        const int idx = atoi(a1);
        if (idx < 0 || idx >= SERVO_COUNT)
        {
            Serial.println("  zly numer serwa (0-3)");
            return;
        }
        gSweep[idx] = false;
        servoWriteUs((uint8_t)idx, atoi(a2));
        Serial.printf("  serwo %d (%s): %u us\n", idx, SERVO_NAMES[idx], gServoUs[idx]);
    }
    else if (!strcmp(cmd, "sweep") && a1)
    {
        if (!strcmp(a1, "all"))
            for (uint8_t i = 0; i < SERVO_COUNT; ++i)
                gSweep[i] = true;
        else
        {
            const int idx = atoi(a1);
            if (idx < 0 || idx >= SERVO_COUNT)
            {
                Serial.println("  zly numer serwa (0-3)");
                return;
            }
            gSweep[idx] = true;
        }
        Serial.println("  sweep wlaczony (c = stop)");
    }
    else if (!strcmp(cmd, "mode") && a1)
    {
        if (!strcmp(a1, "esc"))
            throttleSetMode(ThrottleMode::Esc);
        else if (!strcmp(a1, "dc"))
            throttleSetMode(ThrottleMode::Dc);
        else
        {
            Serial.println("  mode esc albo mode dc");
            return;
        }
        Serial.printf("  tryb gazu: %s, gaz 0 %%\n", gThrottleMode == ThrottleMode::Esc ? "ESC" : "DC");
    }
    else if (!strcmp(cmd, "t") && a1)
    {
        throttleSet(atoi(a1));
        Serial.printf("  gaz %u %% (%s)\n", gThrottlePct, gThrottleMode == ThrottleMode::Esc ? "ESC" : "DC");
    }
    else if (!strcmp(cmd, "i2c"))
        i2cScan();
    else if (!strcmp(cmd, "nrf"))
        nrfCheck();
    else if (!strcmp(cmd, "info"))
        printInfoJson();
    else if (!strcmp(cmd, "json"))
        printStatusJson();
    else if (!strcmp(cmd, "stream") && a1)
    {
        gStream = !strcmp(a1, "on");
        Serial.printf("  stream %s\n", gStream ? "on" : "off");
    }
    else if (!strcmp(cmd, "bat"))
        Serial.printf("  bateria: %lu mV (bez pakietu ok. 0)\n", (unsigned long)batteryMv());
    else
        Serial.println("  nieznana komenda, wpisz help");
}

static void serialTick()
{
    static char buf[64];
    static uint8_t len = 0;
    while (Serial.available())
    {
        const char ch = (char)Serial.read();
        if (ch == '\r')
            continue;
        if (ch == '\n')
        {
            buf[len] = '\0';
            Serial.printf("> %s\n", buf);
            handleLine(buf);
            len = 0;
        }
        else if (len < sizeof(buf) - 1)
            buf[len++] = ch;
    }
}

// ---------------------------------------------------------------------------

void setup()
{
    gPrefs.begin("rxplane", false);

    // Outputs first: servos centred and throttle at 0 % before anything else.
    outputsInit();

    Serial.begin(SERIAL_BAUD);
    const uint32_t start = millis();
    while (!Serial && millis() - start < 2000)
        delay(10);

    analogSetPinAttenuation(PIN_BATTERY, ADC_11db);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
    SPI.begin(PIN_NRF_SCK, PIN_NRF_MISO, PIN_NRF_MOSI, PIN_NRF_CSN);

    printHelp();
    Serial.println(F("--- autotest ---"));
    i2cScan();
    nrfCheck();
    Serial.printf("  bateria: %lu mV\n", (unsigned long)batteryMv());
    printStat();
}

void loop()
{
    serialTick();
    sweepTick();

    if (gStream && millis() - gStreamLastMs >= 200)
    {
        gStreamLastMs = millis();
        printStatusJson();
    }

    if (gThrottlePct > 0 && millis() - gThrottleSetAtMs > BENCH_THROTTLE_TIMEOUT_MS)
    {
        throttleSet(0);
        Serial.println("  gaz automatycznie na 0 % (10 s bez komendy t)");
    }
}
