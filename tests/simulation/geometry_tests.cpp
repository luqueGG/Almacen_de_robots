#include <cstdlib>
#include <random>

#include "grid_fixtures.hpp"
#include "test_support.hpp"
#include "warehouse/geometry.hpp"

using warehouse::Cell;
using warehouse::findPath;
using warehouse::Grid;
using warehouse::Tile;
using fixtures::gridFrom;

namespace {

// Verifica que una ruta sea valida: sin celda inicial, pasos cardinales,
// todas las celdas transitables y termina en el destino.
void checkRouteShape(const Grid& g, Cell start, Cell goal, const std::vector<Cell>& route) {
    CHECK(!route.empty());
    CHECK(!(route.front() == start));
    CHECK_EQ(route.back(), goal);
    Cell prev = start;
    for (const Cell& c : route) {
        CHECK(warehouse::walkable(g, c));
        CHECK_EQ(std::abs(c.x - prev.x) + std::abs(c.y - prev.y), 1);
        prev = c;
    }
}

} // namespace

TEST_CASE("validGrid rechaza dimensiones o celdas inconsistentes") {
    CHECK(!warehouse::validGrid(Grid{}));
    CHECK(!warehouse::validGrid(Grid{2, 2, {Tile::Floor, Tile::Floor, Tile::Floor}}));
    CHECK(!warehouse::validGrid(Grid{-1, 2, {}}));
    CHECK(warehouse::validGrid(gridFrom({"..", ".."})));
}

TEST_CASE("inBounds respeta los limites") {
    const Grid g = gridFrom({"...", "..."});
    CHECK(warehouse::inBounds(g, {0, 0}));
    CHECK(warehouse::inBounds(g, {2, 1}));
    CHECK(!warehouse::inBounds(g, {3, 0}));
    CHECK(!warehouse::inBounds(g, {0, 2}));
    CHECK(!warehouse::inBounds(g, {-1, 0}));
    CHECK(!warehouse::inBounds(g, {0, -1}));
}

TEST_CASE("walkable: estantes y muros no, estaciones si") {
    const Grid g = gridFrom({".S#PCD"});
    CHECK(warehouse::walkable(g, {0, 0}));
    CHECK(!warehouse::walkable(g, {1, 0}));
    CHECK(!warehouse::walkable(g, {2, 0}));
    CHECK(warehouse::walkable(g, {3, 0}));
    CHECK(warehouse::walkable(g, {4, 0}));
    CHECK(warehouse::walkable(g, {5, 0}));
    CHECK(!warehouse::walkable(g, {6, 0}));
}

TEST_CASE("inicio == destino devuelve ruta vacia") {
    const Grid g = gridFrom({"...", "..."});
    const auto r = findPath(g, {1, 1}, {1, 1});
    CHECK(r.has_value());
    CHECK(r->empty());
}

TEST_CASE("vecino adyacente: ruta de un paso sin celda inicial") {
    const Grid g = gridFrom({"..."});
    const auto r = findPath(g, {0, 0}, {1, 0});
    CHECK(r.has_value());
    CHECK_EQ(r->size(), std::size_t{1});
    CHECK_EQ(r->front(), (Cell{1, 0}));
}

TEST_CASE("caminos imposibles devuelven nullopt") {
    const Grid g = gridFrom({
        ".....",
        ".SSS.",
        ".S.S.",
        ".SSS.",
        ".....",
    });
    CHECK(!findPath(g, {0, 0}, {2, 2}).has_value());    // destino encerrado
    CHECK(!findPath(g, {0, 0}, {1, 1}).has_value());    // destino es estante
    CHECK(!findPath(g, {0, 0}, {9, 9}).has_value());    // destino fuera de limites
    CHECK(!findPath(g, {-1, 0}, {4, 4}).has_value());   // inicio fuera de limites
    CHECK(!findPath(Grid{}, {0, 0}, {0, 0}).has_value()); // mapa invalido
}

TEST_CASE("regiones desconectadas por muros") {
    const Grid g = gridFrom({"..#..", "..#..", "..#.."});
    CHECK(!findPath(g, {0, 0}, {4, 2}).has_value());
    CHECK(findPath(g, {3, 0}, {4, 2}).has_value());
}

TEST_CASE("sin diagonales: ruta en L tiene longitud Manhattan") {
    const Grid g = gridFrom({"....", "....", "...."});
    const auto r = findPath(g, {0, 0}, {3, 2});
    CHECK(r.has_value());
    CHECK_EQ(r->size(), std::size_t{5});
    checkRouteShape(g, {0, 0}, {3, 2}, *r);
}

TEST_CASE("desvio alrededor de estanterias con longitud optima") {
    const Grid g = gridFrom({
        "..........",
        ".SSSSSSSS.",
        "..........",
    });
    const auto r = findPath(g, {4, 0}, {4, 2});
    CHECK(r.has_value());
    checkRouteShape(g, {4, 0}, {4, 2}, *r);
    CHECK_EQ(static_cast<int>(r->size()), *fixtures::bfsDistance(g, {4, 0}, {4, 2}));
    CHECK_EQ(r->size(), std::size_t{10});
}

TEST_CASE("bloqueados fuerzan desvio y no modifican el mapa") {
    const Grid g = gridFrom({"...", "...", "..."});
    const Grid copy = g;
    const std::vector<Cell> blocked{{1, 0}, {1, 1}};
    const auto r = findPath(g, {0, 0}, {2, 0}, blocked);
    CHECK(r.has_value());
    checkRouteShape(g, {0, 0}, {2, 0}, *r);
    for (const Cell& c : *r) {
        CHECK(!(c == Cell{1, 0}));
        CHECK(!(c == Cell{1, 1}));
    }
    CHECK_EQ(r->size(), std::size_t{6});
    CHECK(g.cells == copy.cells);
    CHECK_EQ(g.width, copy.width);
}

TEST_CASE("destino bloqueado devuelve nullopt") {
    const Grid g = gridFrom({"...", "..."});
    CHECK(!findPath(g, {0, 0}, {2, 1}, {{2, 1}}).has_value());
}

TEST_CASE("inicio ocupado por el propio robot y bloqueados fuera de limites se ignoran") {
    const Grid g = gridFrom({"...", "..."});
    const auto r = findPath(g, {0, 0}, {2, 0}, {{0, 0}, {-5, 3}, {100, 100}});
    CHECK(r.has_value());
    CHECK_EQ(r->size(), std::size_t{2});
}

TEST_CASE("bloqueo total por ocupantes devuelve nullopt") {
    const Grid g = gridFrom({".S.", ".S.", "..."});
    CHECK(!findPath(g, {0, 0}, {2, 0}, {{1, 2}}).has_value());
}

TEST_CASE("desempate determinista en mapa abierto") {
    const Grid g = gridFrom({"...", "...", "..."});
    const auto r = findPath(g, {0, 0}, {2, 2});
    CHECK(r.has_value());
    // Orden (f, h, indice fila-major): avanza primero en x por la fila 0.
    const std::vector<Cell> expected{{1, 0}, {2, 0}, {2, 1}, {2, 2}};
    CHECK(*r == expected);
    for (int i = 0; i < 20; ++i) CHECK(*findPath(g, {0, 0}, {2, 2}) == expected);
}

TEST_CASE("optimalidad frente a BFS en el mapa del almacen (semilla fija)") {
    const Grid g = gridFrom(fixtures::warehouseRows());
    std::vector<Cell> free;
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x)
            if (warehouse::walkable(g, {x, y})) free.push_back({x, y});
    std::mt19937 rng(12345u);
    std::uniform_int_distribution<std::size_t> pick(0, free.size() - 1);
    for (int i = 0; i < 400; ++i) {
        const Cell a = free[pick(rng)], b = free[pick(rng)];
        std::vector<Cell> blocked;
        if (i % 2 == 0) blocked = {free[pick(rng)], free[pick(rng)], free[pick(rng)]};
        const auto r = findPath(g, a, b, blocked);
        const auto d = fixtures::bfsDistance(g, a, b, blocked);
        CHECK_EQ(r.has_value(), d.has_value());
        if (!r) continue;
        CHECK_EQ(static_cast<int>(r->size()), *d);
        if (!(a == b)) checkRouteShape(g, a, b, *r);
    }
}

TEST_MAIN()
