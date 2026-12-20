#pragma once
#include <stddef.h>
#include <stdint.h>

// Bluetooth LE link for the phone config page: Nordic UART Service (NUS).
//   service 6E400001-B5A3-F393-E0A9-E50E24DCCA9E
//   RX 6E400002 (write / write without response): commands from the phone
//   TX 6E400003 (notify): console output to the phone
// Advertises as BLE_DEVICE_NAME. Same text protocol as the USB console.
//
// Sending never blocks the loop: console output goes into a ring buffer and
// bleLinkTick() sends one chunk of at most (MTU - 3) bytes per call.
//
// TODO (protocol v2): switch BLE off when the model is armed (bleSetEnabled(false))
// and back on when disarmed on the ground. 2.4 GHz next to the nRF24 is fine on
// the bench, not in flight.

void bleLinkInit();               // starts BLE if enabled in NVS
void bleLinkTick();               // sends queued output, restarts advertising
// on/off at runtime; persist = store in NVS (off without persist: until the next restart,
// e.g. before a flight). Returns false on error.
bool bleSetEnabled(bool on, bool persist);
void bleDropClient();             // ESP ends the connection itself after sending what is queued
bool bleEnabled();
bool bleConnected();              // a client is connected and subscribed to TX
size_t bleLinkFree();             // free space in the output buffer
void bleLinkWrite(const uint8_t *data, size_t len); // drops what does not fit
int bleLinkRead();                // next received byte or -1
