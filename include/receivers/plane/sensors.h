#pragma once
#include <Arduino.h>

// I2C sensors: MPU-6500/9250/9255/6050 (IMU) and BMP280/BME280 (baro).

struct ImuData
{
    float ax, ay, az; // g (range +-2 g)
    float gx, gy, gz; // deg/s (range +-250 dps)
    float tempC;
};

struct BaroData
{
    float tempC;
    float pressPa;
    float altM; // relative to the reference taken after start / "alt0"
};

void sensorsInit(); // Wire.begin + IMU/baro detection
// Prints the I2C scan, remembers the device list for JSON, re-detects IMU/baro.
void sensorsScan();

bool imuRead(ImuData &d); // gyro with the saved bias subtracted

enum class GyroZeroResult : uint8_t
{
    Ok,
    NoImu,
    Moved, // gyro spread or |a| off 1 g: board was moving
    SaveFailed
};
// Averages the gyro at rest (~1 s, blocking), saves the bias to NVS.
// bias[] gets the measured mean also when the result is Moved.
GyroZeroResult imuZeroGyro(float bias[3]);
bool imuResetGyroBias(); // bias = 0, saved
void imuGyroBias(float bias[3]);
bool baroRead(BaroData &d);
void baroZero(); // next reading becomes the altitude reference

// Device list from the last scan: [{"a":"0x68","n":"MPU-9255"},...]
const String &sensorsI2cJson();
// Appends ,"imu":{...}|null,"gyroBias":[x,y,z],"baro":{...}|null to a status JSON object.
void sensorsJson(String &out);
