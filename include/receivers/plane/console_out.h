#pragma once
#include <Print.h>

// Console output sink: everything goes to USB Serial and, when a phone is
// connected over BLE, to the BLE link too. Use Out.printf / Out.println
// instead of Serial in console code.
class ConsoleOut : public Print
{
public:
    size_t write(uint8_t c) override;
    size_t write(const uint8_t *buf, size_t len) override;
    // Low-priority lines (stream, telemetry): skip BLE for this line when its
    // buffer is short, so answers to commands never get lost behind them.
    void setBleMuted(bool m) { mBleMuted = m; }

private:
    bool mBleMuted = false;
};

extern ConsoleOut Out;
