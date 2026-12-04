// Construccion de cuadriculas de prueba a partir de texto ASCII.
//   '.' Floor  'S' Shelf  '#' Wall  'P' Pickup  'C' Charge  'D' Delivery
#pragma once

#include <cstddef>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "warehouse/contracts.hpp"
#include "warehouse/geometry.hpp"

namespace fixtures {

inline warehouse::Grid gridFrom(const std::vector<std::string>& rows) {
    using warehouse::Tile;
    warehouse::Grid g;
    g.height = static_cast<int>(rows.size());
    g.width = rows.empty() ? 0 : static_cast<int>(rows.front().size());
    for (const auto& r : rows) {
        if (static_cast<int>(r.size()) != g.width) throw std::invalid_argument("fila irregular");
        for (char ch : r) {
            switch (ch) {
            case '.': g.cells.push_back(Tile::Floor); break;
            case 'S': g.cells.push_back(Tile::Shelf); break;
            case '#': g.cells.push_back(Tile::Wall); break;
            case 'P': g.cells.push_back(Tile::Pickup); break;
            case 'C': g.cells.push_back(Tile::Charge); break;
            case 'D': g.cells.push_back(Tile::Delivery); break;
            default: throw std::invalid_argument("caracter desconocido");
            }
        }
    }
    return g;
}

// BFS de referencia (independiente de A*) para verificar optimalidad.
inline std::optional<int> bfsDistance(const warehouse::Grid& g, warehouse::Cell s, warehouse::Cell t,
                                      const std::vector<warehouse::Cell>& blocked = {}) {
    using warehouse::Cell;
    if (!warehouse::walkable(g, s) || !warehouse::walkable(g, t)) return std::nullopt;
    auto idx = [&](Cell c) { return static_cast<std::size_t>(c.y * g.width + c.x); };
    std::vector<int> dist(g.cells.size(), -1);
    std::vector<char> blk(g.cells.size(), 0);
    for (Cell b : blocked) if (warehouse::inBounds(g, b) && !(b == s)) blk[idx(b)] = 1;
    if (blk[idx(t)]) return std::nullopt;
    std::deque<Cell> q{s};
    dist[idx(s)] = 0;
    const Cell dirs[4] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
    while (!q.empty()) {
        Cell c = q.front();
        q.pop_front();
        if (c == t) return dist[idx(c)];
        for (Cell d : dirs) {
            Cell n{c.x + d.x, c.y + d.y};
            if (!warehouse::walkable(g, n) || blk[idx(n)] || dist[idx(n)] >= 0) continue;
            dist[idx(n)] = dist[idx(c)] + 1;
            q.push_back(n);
        }
    }
    return std::nullopt;
}

// Copia del mapa por defecto (data/warehouse.json) para pruebas sin I/O.
inline const std::vector<std::string>& warehouseRows() {
    static const std::vector<std::string> rows{
        "####################",
        "#..................#",
        "#C.SSSS..SSSS..SS.D#",
        "#..P........P......#",
        "#..................#",
        "#..SSSS..SSSS..SS..#",
        "#.....P........P...#",
        "#..................#",
        "#..................#",
        "#..SSSS..SSSS..SS..#",
        "#..P........P......#",
        "#..................#",
        "#C.SSSS..SSSS..SS.D#",
        "#..................#",
        "#..................#",
        "####################",
    };
    return rows;
}

} // namespace fixtures
