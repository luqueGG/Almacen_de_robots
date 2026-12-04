#include "warehouse/robot_logic.hpp"

#include <cstddef>

#include "warehouse/geometry.hpp"

namespace warehouse {

std::optional<Cell> chooseTarget(const Grid& g, Cell from, Tile type) {
    if (!validGrid(g) || !walkable(g, from)) return std::nullopt;

    std::optional<Cell> best;
    std::size_t bestLen = 0;
    // Recorrido fila-major: con comparacion estricta, el primer candidato de
    // igual longitud (menor y, luego menor x) gana el desempate.
    for (int y = 0; y < g.height; ++y) {
        for (int x = 0; x < g.width; ++x) {
            const Cell c{x, y};
            if (g.cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(x)] != type) continue;
            const auto route = findPath(g, from, c);
            if (!route) continue;   // solo destinos realmente alcanzables
            if (!best || route->size() < bestLen) {
                best = c;
                bestLen = route->size();
            }
        }
    }
    return best;
}

int batteryAfterMove(int battery) {
    return battery > 0 ? battery - 1 : 0;
}

} // namespace warehouse
