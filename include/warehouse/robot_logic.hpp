// Reglas puras de planificacion de robots (fase 1). El motor (fase 2) es el
// unico propietario de estados, tareas y bateria; estas funciones no tienen
// hilos, sleeps ni I/O.
#pragma once

#include <optional>

#include "warehouse/contracts.hpp"

namespace warehouse {

// Celda de tipo `type` alcanzable mas cercana por longitud de ruta A*.
// Desempate fila-major (menor y, luego menor x). nullopt si ninguna es
// alcanzable. Si `from` ya es de ese tipo devuelve `from`.
std::optional<Cell> chooseTarget(const Grid&, Cell from, Tile type);

// Bateria tras un movimiento confirmado: decrece una unidad, saturada a cero.
int batteryAfterMove(int battery);

} // namespace warehouse
