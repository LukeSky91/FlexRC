#include "receivers/plane/console_out.h"

#include <Arduino.h>

#include "receivers/plane/ble_link.h"

ConsoleOut Out;

size_t ConsoleOut::write(uint8_t c)
{
    return write(&c, 1);
}

size_t ConsoleOut::write(const uint8_t *buf, size_t len)
{
    Serial.write(buf, len);
    if (!mBleMuted && bleConnected())
        bleLinkWrite(buf, len);
    return len;
}
