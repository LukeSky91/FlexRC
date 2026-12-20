#include "receivers/plane/radio.h"

#include <Arduino.h>
#include <RF24.h>
#include <SPI.h>

#include "receivers/plane/config.h"
#include "receivers/plane/console_out.h"
#include "receivers/plane/outputs.h"

static RF24 gRadio(PIN_NRF_CE, PIN_NRF_CSN);
static bool gNrfOk = false;

void radioInit()
{
    SPI.begin(PIN_NRF_SCK, PIN_NRF_MISO, PIN_NRF_MOSI, PIN_NRF_CSN);
}

void radioCheck()
{
    if (throttleDcIa2())
    {
        gNrfOk = false;
        Out.println("  nRF24: wylaczony, GP10 = IA2 sterownika DC (dcia2 off + restart przywraca)");
        return;
    }
    const bool begun = gRadio.begin(&SPI);
    const bool connected = begun && gRadio.isChipConnected();
    gNrfOk = connected;
    Out.printf("  nRF24: %s\n", connected ? "OK, odpowiada po SPI" : "BRAK odpowiedzi (sprawdz 3V3, 100 uF, CE/CSN/SCK/MOSI/MISO)");
    if (connected)
        Out.printf("  wariant: %s\n", gRadio.isPVariant() ? "nRF24L01+" : "nRF24L01 (bez +)");
}

bool radioOk()
{
    return gNrfOk;
}
