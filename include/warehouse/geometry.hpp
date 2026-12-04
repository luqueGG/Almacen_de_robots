// Navegacion pura sobre la cuadricula (fase 1). Sin hilos, sin I/O, sin estado.
#pragma once

#include <optional>
#include <vector>

#include "warehouse/contracts.hpp"

namespace warehouse {

// true si width/height > 0 y cells.size() == width * height.
bool validGrid(const Grid&);

// true si la celda esta dentro de una cuadricula valida.
bool inBounds(const Grid&, Cell);

// false para Shelf y Wall (y para celdas fuera de limites).
bool walkable(const Grid&, Cell);

// Distancia Manhattan (heuristica de A*).
int manhattan(Cell a, Cell b);

// A* con heuristica Manhattan, cuatro vecinos y desempate determinista.
// La ruta NO incluye la celda inicial e incluye el destino; vacia si
// start == goal; nullopt si es imposible. `blocked` son celdas temporalmente
// ocupadas: se ignoran las que estan fuera de limites y la celda inicial
// (ocupada por el propio robot); un destino bloqueado devuelve nullopt.
// No modifica el mapa.
std::optional<std::vector<Cell>> findPath(const Grid&, Cell start, Cell goal, const std::vector<Cell>& blocked = {});

} // namespace warehouse
