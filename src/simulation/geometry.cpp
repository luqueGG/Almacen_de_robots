#include "warehouse/geometry.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <queue>
#include <tuple>

namespace warehouse {
namespace {

std::size_t indexOf(const Grid& g, Cell c) {
    return static_cast<std::size_t>(c.y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(c.x);
}

Cell cellOf(const Grid& g, std::size_t idx) {
    const auto w = static_cast<std::size_t>(g.width);
    return Cell{static_cast<int>(idx % w), static_cast<int>(idx / w)};
}

// Orden fijo de expansion de vecinos: arriba, izquierda, derecha, abajo
// (orden fila-major de las celdas vecinas). Sin diagonales.
constexpr std::array<Cell, 4> kNeighbours{{{0, -1}, {-1, 0}, {1, 0}, {0, 1}}};

// Entrada de la cola de prioridad. Desempate determinista: menor f, luego
// menor h (mas cerca del destino), luego menor indice fila-major.
struct Node {
    int f;
    int h;
    std::size_t idx;
    bool operator>(const Node& o) const {
        return std::tie(f, h, idx) > std::tie(o.f, o.h, o.idx);
    }
};

} // namespace

bool validGrid(const Grid& g) {
    if (g.width <= 0 || g.height <= 0) return false;
    const auto expected = static_cast<std::size_t>(g.width) * static_cast<std::size_t>(g.height);
    return g.cells.size() == expected;
}

bool inBounds(const Grid& g, Cell c) {
    return validGrid(g) && c.x >= 0 && c.y >= 0 && c.x < g.width && c.y < g.height;
}

bool walkable(const Grid& g, Cell c) {
    if (!inBounds(g, c)) return false;
    const Tile t = g.cells[indexOf(g, c)];
    return t != Tile::Shelf && t != Tile::Wall;
}

int manhattan(Cell a, Cell b) {
    return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

std::optional<std::vector<Cell>> findPath(const Grid& g, Cell start, Cell goal, const std::vector<Cell>& blocked) {
    if (!inBounds(g, start) || !inBounds(g, goal)) return std::nullopt;
    if (!walkable(g, start) || !walkable(g, goal)) return std::nullopt;
    if (start == goal) return std::vector<Cell>{};

    const std::size_t n = g.cells.size();
    std::vector<char> isBlocked(n, 0);
    for (const Cell& b : blocked) {
        if (!inBounds(g, b)) continue;   // bloqueados fuera de limites: ignorar
        if (b == start) continue;        // la celda propia del robot no bloquea
        isBlocked[indexOf(g, b)] = 1;
    }
    if (isBlocked[indexOf(g, goal)]) return std::nullopt;

    constexpr int kInf = std::numeric_limits<int>::max();
    constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();
    std::vector<int> gScore(n, kInf);
    std::vector<std::size_t> parent(n, kNone);
    std::vector<char> closed(n, 0);

    std::priority_queue<Node, std::vector<Node>, std::greater<>> open;
    const std::size_t s = indexOf(g, start);
    const std::size_t t = indexOf(g, goal);
    gScore[s] = 0;
    open.push({manhattan(start, goal), manhattan(start, goal), s});

    while (!open.empty()) {
        const Node cur = open.top();
        open.pop();
        if (closed[cur.idx]) continue;   // entrada obsoleta
        closed[cur.idx] = 1;
        if (cur.idx == t) break;

        const Cell c = cellOf(g, cur.idx);
        for (const Cell& d : kNeighbours) {
            const Cell nb{c.x + d.x, c.y + d.y};
            if (!walkable(g, nb)) continue;
            const std::size_t ni = indexOf(g, nb);
            if (closed[ni] || isBlocked[ni]) continue;
            const int tentative = gScore[cur.idx] + 1;
            if (tentative < gScore[ni]) {   // solo mejoras estrictas: determinista
                gScore[ni] = tentative;
                parent[ni] = cur.idx;
                const int h = manhattan(nb, goal);
                open.push({tentative + h, h, ni});
            }
        }
    }

    if (gScore[t] == kInf) return std::nullopt;

    std::vector<Cell> route;
    route.reserve(static_cast<std::size_t>(gScore[t]));
    for (std::size_t i = t; i != s; i = parent[i]) {
        route.push_back(cellOf(g, i));
    }
    std::reverse(route.begin(), route.end());
    return route;
}

} // namespace warehouse
