#pragma once

// nRF24 on SPI. For now only a presence check, no radio link yet.

void radioInit();  // SPI.begin with the receiver pins
void radioCheck(); // prints the result
bool radioOk();    // result of the last check
