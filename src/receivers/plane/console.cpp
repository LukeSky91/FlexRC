#include "receivers/plane/console.h"

#include <Arduino.h>

#include "receivers/plane/console_out.h"

#include "receivers/plane/battery.h"
#include "receivers/plane/ble_link.h"
#include "receivers/plane/config.h"
#include "receivers/plane/outputs.h"
#include "receivers/plane/radio.h"
#include "receivers/plane/sensors.h"
#include "receivers/plane/servo_cal.h"

static bool gStream = false;    // {"t":"st"} lines for tools/config/index.html
static bool gTelemetry = false; // "#T" lines for the old dashboard

// ---------------------------------------------------------------------------
// Human-readable output
// ---------------------------------------------------------------------------

void consolePrintHelp()
{
    Out.println(F("FlexRC odbiornik samolotu - etap 1 (test stykowki)"));
    Out.println(F("  help              ta lista"));
    Out.println(F("  stat              stan wyjsc"));
    Out.println(F("  s <0-3> <us>      serwo surowo 0=lotka L 1=lotka P 2=wysokosc 3=kierunek, 500-2500 us"));
    Out.println(F("  p <0-3> <-100..100>  serwo w % przez kalibracje (0 = srodek)"));
    Out.println(F("  sweep <0-3|all>   ruch tam i z powrotem w zakresie kalibracji (stop: c)"));
    Out.println(F("  c                 serwa na srodek z kalibracji, gaz 0 %"));
    Out.println(F("  cal               kalibracja serw (min/srodek/max/odwrocenie)"));
    Out.println(F("  cal <i> <min> <srodek> <max> <rev 0|1>   ustaw (w RAM)"));
    Out.println(F("  calsave | calreset   zapisz do pamieci | domyslne (w RAM, potem calsave)"));
    Out.println(F("  mode esc|dc       tryb wyjscia gazu (zmiana zeruje gaz, zapamietany)"));
    Out.println(F("  t <0-100>         gaz w %, sam wraca do 0 po 10 s"));
    Out.println(F("  i2c               skan I2C (MPU, BMP)"));
    Out.println(F("  nrf               test nRF24 po SPI"));
    Out.println(F("  bat               napiecie z dzielnika"));
    Out.println(F("  alt0              zeruj wysokosc wzgledna (BMP)"));
    Out.println(F("  gcal | gcal reset zeruj zyroskop (plytka nieruchomo, 1 s) | usun kalibracje"));
    Out.println(F("  tel 1|0           telemetria #T (wl./wyl.)"));
    Out.println(F("  info | json | stream on|off   dane dla strony (JSON)"));
    Out.println(F("  ble on|off        Bluetooth: on (zapamietane) | off do restartu (np. przed lotem)"));
    Out.println(F("  ble off save      Bluetooth wylaczony na stale (wlaczenie: ble on przez USB)"));
    Out.println(F("  ble drop          rozlacz telefon (strona wysyla przy Rozlacz)"));
    Out.println(F("  dcmin <0-90>      tryb DC: wypelnienie przy 1 % (start silnika), zapamietane"));
    Out.println(F("  dcfreq <500-20000>  tryb DC: czestotliwosc PWM w Hz (zeruje gaz), zapamietane"));
    Out.println(F("  dccurve lin|exp   tryb DC: krzywa gazu (exp = kwadratowa)"));
    Out.println(F("  dcramp <0-2000>   tryb DC: rampa w ms na 0->100 % (0 = brak)"));
    Out.println(F("  dcia2 on|off      GP10 jako IA2 sterownika DC zamiast CE nRF24"));
    Out.println(F("  dcdecay fast|slow | dcdir fwd|rev | dcbrake   (wymaga dcia2 on; kierunek tylko przy 0 %)"));
}

void consolePrintStat()
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        Out.printf("  serwo %u (%s, GP%u): %u us%s\n", i, servoName(i), servoPin(i), servoUs(i), servoSweep(i) ? " [sweep]" : "");
    Out.printf("  gaz (GP%u): %u %%, tryb %s\n", PIN_THROTTLE, throttlePct(), throttleMode() == ThrottleMode::Esc ? "ESC" : "DC");
}

// ---------------------------------------------------------------------------
// JSON lines for the config page
// ---------------------------------------------------------------------------

static void printInfoJson()
{
    Out.printf("{\"t\":\"info\",\"dev\":\"%s\",\"fw\":\"%s\",\"board\":\"%s\",\"servos\":[", FW_NAME, FW_VERSION, FW_BOARD);
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
        Out.printf("%s{\"n\":\"%s\",\"pin\":%u}", i ? "," : "", servoName(i), servoPin(i));
    String cal;
    servoCalJson(cal);
    float gb[3];
    imuGyroBias(gb);
    Out.printf("],\"thrPin\":%u,\"thrTimeoutMs\":%lu,\"hardMin\":%u,\"hardMax\":%u,\"cal\":%s,\"saved\":%s,\"gyroBias\":[%.2f,%.2f,%.2f],\"ble\":%s,\"bleConn\":%s,\"dcMin\":%u,\"dcFreq\":%u,\"dcIa2\":%s}\n",
                  PIN_THROTTLE, (unsigned long)BENCH_THROTTLE_TIMEOUT_MS, SERVO_US_HARD_MIN, SERVO_US_HARD_MAX,
                  cal.c_str(), servoCalSaved() ? "true" : "false", gb[0], gb[1], gb[2],
                  bleEnabled() ? "true" : "false", bleConnected() ? "true" : "false", throttleDcMin(), throttleDcFreq(), throttleDcIa2() ? "true" : "false");
}

static void printGcalJson(bool ok, const float b[3], const char *msg)
{
    Out.printf("{\"t\":\"gcal\",\"ok\":%s,\"bias\":[%.2f,%.2f,%.2f],\"msg\":\"%s\"}\n", ok ? "true" : "false", b[0], b[1], b[2], msg);
}

static void gyroCalCommand(const char *arg)
{
    float b[3] = {0, 0, 0};
    if (arg && !strcmp(arg, "reset"))
    {
        const bool ok = imuResetGyroBias();
        const char *msg = ok ? "kalibracja zyroskopu usunieta" : "blad zapisu";
        Out.printf("  %s\n", msg);
        printGcalJson(ok, b, msg);
        return;
    }
    Out.println("  zerowanie zyroskopu, nie ruszaj plytki (1 s)...");
    const GyroZeroResult r = imuZeroGyro(b);
    const char *msg = r == GyroZeroResult::Ok      ? "zyroskop wyzerowany"
                      : r == GyroZeroResult::Moved ? "ruszalo sie, powtorz"
                      : r == GyroZeroResult::NoImu ? "brak MPU"
                                                   : "blad zapisu";
    Out.printf("  %s (srednia %.2f / %.2f / %.2f deg/s)\n", msg, b[0], b[1], b[2]);
    if (r != GyroZeroResult::Ok)
        imuGyroBias(b); // report the bias still in use
    printGcalJson(r == GyroZeroResult::Ok, b, msg);
}

// Sent after every calibration change.
static void printCalJson()
{
    String s = "{\"t\":\"cal\",\"cal\":";
    servoCalJson(s);
    s += ",\"saved\":";
    s += servoCalSaved() ? "true" : "false";
    s += '}';
    Out.println(s);
}

static void printCal()
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        const ServoCal &c = servoCalGet(i);
        Out.printf("  serwo %u (%s): min %u, srodek %u, max %u us%s\n", i, servoName(i), c.minUs, c.centerUs, c.maxUs,
                      c.reverse ? ", odwrocone" : "");
    }
    Out.printf("  %s\n", servoCalSaved() ? "zapisane" : "NIEZAPISANE (calsave)");
}

static void printStatusJson()
{
    String s;
    s.reserve(512);
    s += "{\"t\":\"st\",\"ms\":";
    s += millis();
    s += ",\"servo\":[";
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        if (i)
            s += ',';
        s += servoUs(i);
    }
    s += "],\"sweep\":[";
    for (uint8_t i = 0; i < SERVO_COUNT; ++i)
    {
        if (i)
            s += ',';
        s += servoSweep(i) ? '1' : '0';
    }
    s += "],\"thr\":";
    s += throttlePct();
    s += ",\"dcMin\":";
    s += throttleDcMin();
    s += ",\"dcFreq\":";
    s += throttleDcFreq();
    s += ",\"dc\":{\"curve\":\"";
    s += throttleDcCurveExp() ? "exp" : "lin";
    s += "\",\"ramp\":";
    s += throttleDcRamp();
    s += ",\"ia2\":";
    s += throttleDcIa2() ? "true" : "false";
    s += ",\"decay\":\"";
    s += throttleDcSlow() ? "slow" : "fast";
    s += "\",\"dir\":\"";
    s += throttleDcRev() ? "rev" : "fwd";
    s += "\",\"brake\":";
    s += throttleDcBraking() ? "true" : "false";
    s += ",\"out\":";
    s += throttleDcOutPct();
    s += ",\"duty\":";
    s += throttleDcDutyPermille() / 10.0f;
    s += "}";
    s += ",\"mode\":\"";
    s += throttleModeName();
    s += "\",\"bat\":";
    s += batteryMv();
    s += ",\"nrf\":";
    s += radioOk() ? "true" : "false";
    s += ",\"i2c\":";
    s += sensorsI2cJson();
    sensorsJson(s);
    s += '}';
    Out.println(s);
}

// "#T {json}": format of the earlier dashboard, kept for compatibility.
static void printTelemetry()
{
    Out.printf("#T {\"ms\":%lu,\"s\":[%u,%u,%u,%u],\"sw\":[%u,%u,%u,%u],\"t\":%u,\"tm\":\"%s\",\"tl\":%lu,\"bat\":%lu,\"nrf\":%u",
                  (unsigned long)millis(), servoUs(0), servoUs(1), servoUs(2), servoUs(3),
                  servoSweep(0), servoSweep(1), servoSweep(2), servoSweep(3), throttlePct(),
                  throttleModeName(), (unsigned long)throttleLeftMs(),
                  (unsigned long)batteryMv(), radioOk() ? 1u : 0u);

    ImuData m;
    if (imuRead(m))
        Out.printf(",\"mpu\":{\"a\":[%.3f,%.3f,%.3f],\"g\":[%.1f,%.1f,%.1f],\"tc\":%.1f}",
                      m.ax, m.ay, m.az, m.gx, m.gy, m.gz, m.tempC);
    else
        Out.print(",\"mpu\":null");

    BaroData b;
    if (baroRead(b))
        Out.printf(",\"bmp\":{\"tc\":%.2f,\"hpa\":%.2f,\"alt\":%.2f}}\n", b.tempC, b.pressPa / 100.0f, b.altM);
    else
        Out.print(",\"bmp\":null}\n");
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

static bool parseServoIdx(const char *arg, uint8_t &idx)
{
    const int v = atoi(arg);
    if (v < 0 || v >= SERVO_COUNT)
    {
        Out.println("  zly numer serwa (0-3)");
        return false;
    }
    idx = (uint8_t)v;
    return true;
}

static void handleLine(char *line)
{
    char *cmd = strtok(line, " \t");
    if (!cmd)
        return;
    char *a1 = strtok(nullptr, " \t");
    char *a2 = strtok(nullptr, " \t");

    if (!strcmp(cmd, "help"))
        consolePrintHelp();
    else if (!strcmp(cmd, "stat"))
        consolePrintStat();
    else if (!strcmp(cmd, "c"))
    {
        outputsSafe();
        Out.println("  srodek, gaz 0 %");
    }
    else if (!strcmp(cmd, "s") && a1 && a2)
    {
        uint8_t idx;
        if (!parseServoIdx(a1, idx))
            return;
        servoSetSweep(idx, false);
        servoWriteUs(idx, atoi(a2));
        Out.printf("  serwo %u (%s): %u us\n", idx, servoName(idx), servoUs(idx));
    }
    else if (!strcmp(cmd, "p") && a1 && a2)
    {
        uint8_t idx;
        if (!parseServoIdx(a1, idx))
            return;
        int v = atoi(a2);
        v = v < -100 ? -100 : v > 100 ? 100 : v;
        servoSetSweep(idx, false);
        servoWriteLogical(idx, v * 10);
        Out.printf("  serwo %u (%s): %d %% -> %u us\n", idx, servoName(idx), v, servoUs(idx));
    }
    else if (!strcmp(cmd, "cal"))
    {
        if (!a1)
        {
            printCal();
            return;
        }
        char *a3 = strtok(nullptr, " \t");
        char *a4 = strtok(nullptr, " \t");
        char *a5 = strtok(nullptr, " \t");
        uint8_t idx;
        if (!parseServoIdx(a1, idx))
            return;
        if (!a2 || !a3 || !a4)
        {
            Out.println("  cal <i> <min> <srodek> <max> <rev 0|1>");
            return;
        }
        const ServoCal c{(uint16_t)atoi(a2), (uint16_t)atoi(a3), (uint16_t)atoi(a4), a5 ? atoi(a5) != 0 : servoCalGet(idx).reverse};
        if (!servoCalSet(idx, c))
        {
            Out.printf("  zla kalibracja: wymagane %u <= min < srodek < max <= %u\n", SERVO_US_HARD_MIN, SERVO_US_HARD_MAX);
            return;
        }
        Out.printf("  serwo %u: min %u, srodek %u, max %u us%s (niezapisane)\n", idx, c.minUs, c.centerUs, c.maxUs,
                      c.reverse ? ", odwrocone" : "");
        printCalJson();
    }
    else if (!strcmp(cmd, "calsave"))
    {
        Out.println(servoCalSave() ? "  kalibracja zapisana" : "  BLAD zapisu kalibracji");
        printCalJson();
    }
    else if (!strcmp(cmd, "calreset"))
    {
        servoCalReset();
        Out.println("  kalibracja domyslna (w RAM, calsave zapisuje)");
        printCalJson();
    }
    else if (!strcmp(cmd, "sweep") && a1)
    {
        if (!strcmp(a1, "all"))
            for (uint8_t i = 0; i < SERVO_COUNT; ++i)
                servoSetSweep(i, true);
        else
        {
            uint8_t idx;
            if (!parseServoIdx(a1, idx))
                return;
            servoSetSweep(idx, true);
        }
        Out.println("  sweep wlaczony (c = stop)");
    }
    else if (!strcmp(cmd, "mode") && a1)
    {
        if (!strcmp(a1, "esc"))
            throttleSetMode(ThrottleMode::Esc);
        else if (!strcmp(a1, "dc"))
            throttleSetMode(ThrottleMode::Dc);
        else
        {
            Out.println("  mode esc albo mode dc");
            return;
        }
        Out.printf("  tryb gazu: %s, gaz 0 %%\n", throttleMode() == ThrottleMode::Esc ? "ESC" : "DC");
    }
    else if (!strcmp(cmd, "t") && a1)
    {
        throttleSet(atoi(a1));
        Out.printf("  gaz %u %% (%s)\n", throttlePct(), throttleMode() == ThrottleMode::Esc ? "ESC" : "DC");
    }
    else if (!strcmp(cmd, "i2c"))
        sensorsScan();
    else if (!strcmp(cmd, "alt0"))
    {
        baroZero();
        Out.println("  wysokosc wzgledna wyzerowana");
    }
    else if (!strcmp(cmd, "gcal"))
        gyroCalCommand(a1);
    else if (!strcmp(cmd, "tel") && a1)
    {
        gTelemetry = atoi(a1) != 0;
        Out.printf("  telemetria %s\n", gTelemetry ? "wlaczona" : "wylaczona");
    }
    else if (!strcmp(cmd, "nrf"))
        radioCheck();
    else if (!strcmp(cmd, "bat"))
        Out.printf("  bateria: %lu mV (bez pakietu ok. 0)\n", (unsigned long)batteryMv());
    else if (!strcmp(cmd, "info"))
        printInfoJson();
    else if (!strcmp(cmd, "json"))
        printStatusJson();
    else if (!strcmp(cmd, "stream") && a1)
    {
        gStream = !strcmp(a1, "on");
        Out.printf("  stream %s\n", gStream ? "on" : "off");
    }
    else if (!strcmp(cmd, "ble") && a1 && !strcmp(a1, "on"))
        Out.println(bleSetEnabled(true, true) ? "  Bluetooth wlaczony (zapamietane), nazwa " BLE_DEVICE_NAME : "  BLAD startu Bluetooth");
    else if (!strcmp(cmd, "ble") && a1 && !strcmp(a1, "off"))
    {
        const bool save = a2 && !strcmp(a2, "save");
        Out.println(save ? "  Bluetooth wylaczony na stale (ble on przez USB wlacza)" : "  Bluetooth wylaczony do restartu");
        bleSetEnabled(false, save);
    }
    else if (!strcmp(cmd, "ble") && a1 && !strcmp(a1, "drop"))
    {
        Out.println("  rozlaczam telefon");
        bleDropClient();
    }
    else if (!strcmp(cmd, "dcmin") && a1)
    {
        const int v = atoi(a1);
        if (v < 0 || v > DC_MIN_DUTY_MAX)
            Out.printf("  dcmin 0-%d\n", DC_MIN_DUTY_MAX);
        else
        {
            throttleSetDcMin((uint8_t)v);
            Out.printf("  start silnika DC: %u %% wypelnienia (zapamietane)\n", throttleDcMin());
        }
    }
    else if (!strcmp(cmd, "dcfreq") && a1)
    {
        const long v = atol(a1);
        if (v < DC_FREQ_MIN_HZ || v > DC_FREQ_MAX_HZ)
            Out.printf("  dcfreq %d-%d\n", DC_FREQ_MIN_HZ, DC_FREQ_MAX_HZ);
        else
        {
            throttleSetDcFreq((uint16_t)v);
            Out.printf("  PWM DC: %u Hz (zapamietane), gaz 0 %%\n", throttleDcFreq());
        }
    }
    else if (!strcmp(cmd, "dcfreq"))
        Out.printf("  PWM DC: %u Hz\n", throttleDcFreq());
    else if (!strcmp(cmd, "dccurve") && a1 && (!strcmp(a1, "lin") || !strcmp(a1, "exp")))
    {
        throttleSetDcCurveExp(!strcmp(a1, "exp"));
        Out.printf("  krzywa DC: %s (zapamietane)\n", throttleDcCurveExp() ? "kwadratowa" : "liniowa");
    }
    else if (!strcmp(cmd, "dcramp") && a1)
    {
        const long v = atol(a1);
        if (v < 0 || v > DC_RAMP_MAX_MS)
            Out.printf("  dcramp 0-%d\n", DC_RAMP_MAX_MS);
        else
        {
            throttleSetDcRamp((uint16_t)v);
            Out.printf("  rampa DC: %u ms (zapamietane)\n", throttleDcRamp());
        }
    }
    else if (!strcmp(cmd, "dcia2") && a1 && (!strcmp(a1, "on") || !strcmp(a1, "off")))
    {
        const bool on = !strcmp(a1, "on");
        throttleSetDcIa2(on);
        Out.println(on ? "  GP10 = IA2 sterownika DC, nRF24 wylaczony (zapamietane), gaz 0 %"
                       : "  GP10 zwolniony, nRF24 wroci po restarcie (zapamietane)");
    }
    else if (!strcmp(cmd, "dcdecay") && a1 && (!strcmp(a1, "fast") || !strcmp(a1, "slow")))
        Out.println(throttleSetDcSlow(!strcmp(a1, "slow")) ? (throttleDcSlow() ? "  zanik wolny (slow decay)" : "  zanik szybki (fast decay)")
                                                         : "  wymaga dcia2 on");
    else if (!strcmp(cmd, "dcdir") && a1 && (!strcmp(a1, "fwd") || !strcmp(a1, "rev")))
        Out.println(throttleSetDcRev(!strcmp(a1, "rev")) ? (throttleDcRev() ? "  kierunek: wstecz" : "  kierunek: naprzod")
                                                       : "  kierunek tylko przy gazie 0 % i z dcia2 on");
    else if (!strcmp(cmd, "dcbrake"))
        Out.println(throttleDcBrake() ? "  hamowanie (IA1 = IA2 = 1), gaz 0 %" : "  hamowanie wymaga trybu DC i dcia2 on");
    else if (!strcmp(cmd, "dcmin"))
        Out.printf("  start silnika DC: %u %% wypelnienia\n", throttleDcMin());
    else if (!strcmp(cmd, "ble"))
        Out.printf("  Bluetooth: %s, %s\n", bleEnabled() ? "wlaczony" : "wylaczony", bleConnected() ? "telefon polaczony" : "brak polaczenia");
    else
        Out.println("  nieznana komenda, wpisz help");
}

struct LineBuf
{
    char buf[64];
    uint8_t len = 0;
};

static void feed(LineBuf &lb, char ch)
{
    if (ch == '\r')
        return;
    if (ch == '\n')
    {
        lb.buf[lb.len] = '\0';
        Out.printf("> %s\n", lb.buf);
        handleLine(lb.buf);
        lb.len = 0;
    }
    else if (lb.len < sizeof(lb.buf) - 1)
        lb.buf[lb.len++] = ch;
}

// Same parser for USB and BLE; answers go to both through Out.
static void readCommands()
{
    static LineBuf usb, ble;
    while (Serial.available())
        feed(usb, (char)Serial.read());
    int c;
    while ((c = bleLinkRead()) >= 0)
        feed(ble, (char)c);
}

void consoleTick()
{
    readCommands();

    const uint32_t now = millis();
    static uint32_t streamLastMs = 0;
    if (gStream && now - streamLastMs >= STREAM_PERIOD_MS)
    {
        streamLastMs = now;
        Out.setBleMuted(bleLinkFree() < BLE_STREAM_MIN_FREE);
        printStatusJson();
        Out.setBleMuted(false);
    }
    static uint32_t telLastMs = 0;
    if (gTelemetry && now - telLastMs >= TELEMETRY_PERIOD_MS)
    {
        telLastMs = now;
        Out.setBleMuted(bleLinkFree() < BLE_STREAM_MIN_FREE);
        printTelemetry();
        Out.setBleMuted(false);
    }
}
