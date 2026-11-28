// hal.h — Interfaces de hardware (docs/simulacion.md §1). Clases abstractas puras,
// sin Arduino: el ESP32 (Ruta B) y la placa virtual de sim/ (Ruta A) las implementan.
#pragma once
#include "board_io.h"
#include "clock.h"
#include "console.h"
#include "hart_phy.h"
#include "kv_store.h"
#include "meas_io.h"
#include "worker.h"
