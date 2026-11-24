// hart_describe.h — Texto legible de una trama HART (para CLI, sniffer y logs).
#pragma once
#include "hart_link.h"

namespace hart {
// Escribe una descripción de una línea + decodificación del payload (si se conoce el comando).
// Devuelve el número de caracteres escritos (sin contar el 0 final).
size_t describe_frame(const Frame& f, char* out, size_t max);
}
