#pragma once

// Selects the pin map for the receiver board (set in platformio.ini).
#if defined(RX_PLANE_BOARD_C3ZERO)
#include "receivers/plane/pins_c3zero.h"
#else
#error "No receiver board selected: define RX_PLANE_BOARD_C3ZERO (or a future RX_PLANE_BOARD_S3ZERO)"
#endif
