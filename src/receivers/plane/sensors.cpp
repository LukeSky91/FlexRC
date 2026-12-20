#include "receivers/plane/sensors.h"

#include <Wire.h>

#include "receivers/plane/config.h"
#include "receivers/plane/console_out.h"
#include "receivers/plane/settings.h"

static String gI2cJson = "[]";

// ---------------------------------------------------------------------------
// I2C register helpers
// ---------------------------------------------------------------------------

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

static bool writeReg(uint8_t addr, uint8_t reg, uint8_t val)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

static bool readRegs(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0)
        return false;
    if (Wire.requestFrom(addr, len) != len)
        return false;
    for (uint8_t i = 0; i < len; ++i)
        buf[i] = (uint8_t)Wire.read();
    return true;
}

static const char *mpuName(int who)
{
    return (who == 0x70) ? "MPU-6500" : (who == 0x71) ? "MPU-9250" : (who == 0x73) ? "MPU-9255" : (who == 0x68) ? "MPU-6050" : nullptr;
}

static const char *bmpName(int id)
{
    return (id == 0x58) ? "BMP280" : (id == 0x60) ? "BME280" : nullptr;
}

// ---------------------------------------------------------------------------
// MPU-6500/9250/9255/6050: raw accel/gyro, default ranges +-2 g, +-250 dps
// ---------------------------------------------------------------------------

static uint8_t gMpuAddr = 0; // 0 = not found

static void mpuInit()
{
    gMpuAddr = 0;
    for (uint8_t addr = 0x68; addr <= 0x69; ++addr)
    {
        if (mpuName(readReg(addr, 0x75)))
        {
            writeReg(addr, 0x6B, 0x00); // PWR_MGMT_1: wake up, internal clock
            delay(10);
            gMpuAddr = addr;
            return;
        }
    }
}

// Gyro offset (deg/s), subtracted from every reading. Kept in NVS.
static const uint16_t GYRO_BIAS_VERSION = 1;
struct GyroBiasBlob
{
    uint16_t version;
    float bias[3];
};
static float gGyroBias[3] = {0, 0, 0};

static bool imuReadRaw(ImuData &d)
{
    uint8_t b[14];
    if (!gMpuAddr || !readRegs(gMpuAddr, 0x3B, b, sizeof(b)))
        return false;
    auto s16 = [&](uint8_t i) { return (int16_t)((b[i] << 8) | b[i + 1]); };
    d.ax = s16(0) / 16384.0f;
    d.ay = s16(2) / 16384.0f;
    d.az = s16(4) / 16384.0f;
    d.tempC = s16(6) / 333.87f + 21.0f;
    d.gx = s16(8) / 131.0f;
    d.gy = s16(10) / 131.0f;
    d.gz = s16(12) / 131.0f;
    return true;
}

bool imuRead(ImuData &d)
{
    if (!imuReadRaw(d))
        return false;
    d.gx -= gGyroBias[0];
    d.gy -= gGyroBias[1];
    d.gz -= gGyroBias[2];
    return true;
}

GyroZeroResult imuZeroGyro(float bias[3])
{
    if (!gMpuAddr)
        return GyroZeroResult::NoImu;
    // Blocking ~1 s. Servo/throttle pulses keep running (LEDC hardware).
    float sum[3] = {0, 0, 0}, lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    float aMin = 99.0f, aMax = 0.0f;
    for (uint16_t n = 0; n < GYRO_CAL_SAMPLES; ++n)
    {
        ImuData d;
        if (!imuReadRaw(d))
            return GyroZeroResult::NoImu;
        const float g[3] = {d.gx, d.gy, d.gz};
        for (uint8_t a = 0; a < 3; ++a)
        {
            sum[a] += g[a];
            lo[a] = n ? min(lo[a], g[a]) : g[a];
            hi[a] = n ? max(hi[a], g[a]) : g[a];
        }
        const float an = sqrtf(d.ax * d.ax + d.ay * d.ay + d.az * d.az);
        aMin = min(aMin, an);
        aMax = max(aMax, an);
        delay(GYRO_CAL_PERIOD_MS);
    }
    for (uint8_t a = 0; a < 3; ++a)
        bias[a] = sum[a] / GYRO_CAL_SAMPLES;
    for (uint8_t a = 0; a < 3; ++a)
        if (hi[a] - lo[a] > GYRO_CAL_MAX_SPREAD_DPS)
            return GyroZeroResult::Moved;
    if (fabsf(aMin - 1.0f) > GYRO_CAL_MAX_ACC_DEV_G || fabsf(aMax - 1.0f) > GYRO_CAL_MAX_ACC_DEV_G)
        return GyroZeroResult::Moved;
    GyroBiasBlob blob{GYRO_BIAS_VERSION, {bias[0], bias[1], bias[2]}};
    if (!settingsSaveBlob("gyroBias", &blob, sizeof(blob)))
        return GyroZeroResult::SaveFailed;
    memcpy(gGyroBias, bias, sizeof(gGyroBias));
    return GyroZeroResult::Ok;
}

bool imuResetGyroBias()
{
    memset(gGyroBias, 0, sizeof(gGyroBias));
    GyroBiasBlob blob{GYRO_BIAS_VERSION, {0, 0, 0}};
    return settingsSaveBlob("gyroBias", &blob, sizeof(blob));
}

void imuGyroBias(float bias[3])
{
    memcpy(bias, gGyroBias, sizeof(gGyroBias));
}

static void gyroBiasLoad()
{
    GyroBiasBlob blob;
    if (settingsLoadBlob("gyroBias", &blob, sizeof(blob)) && blob.version == GYRO_BIAS_VERSION)
        memcpy(gGyroBias, blob.bias, sizeof(gGyroBias));
}

// ---------------------------------------------------------------------------
// BMP280/BME280: temperature + pressure (Bosch float compensation)
// ---------------------------------------------------------------------------

static uint8_t gBmpAddr = 0; // 0 = not found
static uint16_t gT1, gP1;
static int16_t gT2, gT3, gP2, gP3, gP4, gP5, gP6, gP7, gP8, gP9;
static float gBaroRefPa = 0.0f; // reference for relative altitude, 0 = take next reading

static void bmpInit()
{
    gBmpAddr = 0;
    for (uint8_t addr = 0x76; addr <= 0x77; ++addr)
    {
        if (!bmpName(readReg(addr, 0xD0)))
            continue;
        uint8_t c[24];
        if (!readRegs(addr, 0x88, c, sizeof(c)))
            continue;
        auto u16 = [&](uint8_t i) { return (uint16_t)(c[i] | (c[i + 1] << 8)); };
        gT1 = u16(0);
        gT2 = (int16_t)u16(2);
        gT3 = (int16_t)u16(4);
        gP1 = u16(6);
        gP2 = (int16_t)u16(8);
        gP3 = (int16_t)u16(10);
        gP4 = (int16_t)u16(12);
        gP5 = (int16_t)u16(14);
        gP6 = (int16_t)u16(16);
        gP7 = (int16_t)u16(18);
        gP8 = (int16_t)u16(20);
        gP9 = (int16_t)u16(22);
        writeReg(addr, 0xF5, 0x10); // config: IIR filter x16
        writeReg(addr, 0xF4, 0x57); // ctrl_meas: temp x2, press x16, normal mode
        gBmpAddr = addr;
        gBaroRefPa = 0.0f;
        return;
    }
}

bool baroRead(BaroData &d)
{
    uint8_t b[6];
    if (!gBmpAddr || !readRegs(gBmpAddr, 0xF7, b, sizeof(b)))
        return false;
    const int32_t adcP = ((int32_t)b[0] << 12) | ((int32_t)b[1] << 4) | (b[2] >> 4);
    const int32_t adcT = ((int32_t)b[3] << 12) | ((int32_t)b[4] << 4) | (b[5] >> 4);
    if (adcT == 0x80000) // no conversion yet
        return false;

    double v1 = (adcT / 16384.0 - gT1 / 1024.0) * gT2;
    double v2 = (adcT / 131072.0 - gT1 / 8192.0);
    v2 = v2 * v2 * gT3;
    const double tFine = v1 + v2;
    d.tempC = (float)(tFine / 5120.0);

    v1 = tFine / 2.0 - 64000.0;
    v2 = v1 * v1 * gP6 / 32768.0;
    v2 = v2 + v1 * gP5 * 2.0;
    v2 = v2 / 4.0 + gP4 * 65536.0;
    v1 = (gP3 * v1 * v1 / 524288.0 + gP2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * gP1;
    if (v1 == 0.0)
        return false;
    double p = 1048576.0 - adcP;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = gP9 * p * p / 2147483648.0;
    v2 = p * gP8 / 32768.0;
    d.pressPa = (float)(p + (v1 + v2 + gP7) / 16.0);

    if (gBaroRefPa <= 0.0f)
        gBaroRefPa = d.pressPa;
    d.altM = 44330.0f * (1.0f - powf(d.pressPa / gBaroRefPa, 0.1903f));
    return true;
}

void baroZero()
{
    gBaroRefPa = 0.0f;
}

// ---------------------------------------------------------------------------

void sensorsInit()
{
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
    mpuInit();
    bmpInit();
    gyroBiasLoad();
}

void sensorsScan()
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
        Out.printf("  0x%02X", addr);
        if (addr == 0x68 || addr == 0x69)
        {
            const int who = readReg(addr, 0x75);
            const char *n = mpuName(who);
            Out.printf("  WHO_AM_I=0x%02X -> %s", who, n ? n : "nieznany");
            name = n ? n : "MPU?";
        }
        else if (addr == 0x76 || addr == 0x77)
        {
            const int id = readReg(addr, 0xD0);
            const char *n = bmpName(id);
            Out.printf("  chip_id=0x%02X -> %s", id, n ? n : "nieznany");
            name = n ? n : "BMP?";
        }
        Out.println();
        char item[40];
        snprintf(item, sizeof(item), "%s{\"a\":\"0x%02X\",\"n\":\"%s\"}", found > 1 ? "," : "", addr, name);
        json += item;
    }
    json += "]";
    gI2cJson = json;
    if (!found)
        Out.println("  brak urzadzen I2C (sprawdz zasilanie 3V3, SDA=GP8, SCL=GP9, pull-upy)");

    mpuInit();
    bmpInit();
}

const String &sensorsI2cJson()
{
    return gI2cJson;
}

void sensorsJson(String &out)
{
    char buf[160];
    ImuData m;
    if (imuRead(m))
    {
        snprintf(buf, sizeof(buf), ",\"imu\":{\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,\"gx\":%.1f,\"gy\":%.1f,\"gz\":%.1f,\"temp\":%.1f}",
                 m.ax, m.ay, m.az, m.gx, m.gy, m.gz, m.tempC);
        out += buf;
    }
    else
        out += ",\"imu\":null";
    snprintf(buf, sizeof(buf), ",\"gyroBias\":[%.2f,%.2f,%.2f]", gGyroBias[0], gGyroBias[1], gGyroBias[2]);
    out += buf;

    BaroData b;
    if (baroRead(b))
    {
        snprintf(buf, sizeof(buf), ",\"baro\":{\"temp\":%.2f,\"hpa\":%.2f,\"alt\":%.2f}", b.tempC, b.pressPa / 100.0f, b.altM);
        out += buf;
    }
    else
        out += ",\"baro\":null";
}
