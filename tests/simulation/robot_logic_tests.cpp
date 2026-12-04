#include "grid_fixtures.hpp"
#include "test_support.hpp"
#include "warehouse/robot_logic.hpp"

using warehouse::Cell;
using warehouse::chooseTarget;
using warehouse::Tile;
using fixtures::gridFrom;

TEST_CASE("batteryAfterMove decrece uno y satura en cero") {
    CHECK_EQ(warehouse::batteryAfterMove(100), 99);
    CHECK_EQ(warehouse::batteryAfterMove(1), 0);
    CHECK_EQ(warehouse::batteryAfterMove(0), 0);
    CHECK_EQ(warehouse::batteryAfterMove(-3), 0);
}

TEST_CASE("chooseTarget prefiere la ruta mas corta aunque la Manhattan sea mayor") {
    const auto g = gridFrom({
        "..S..",
        "..S.C",
        "..S..",
        ".....",
        "C....",
    });
    // Desde (1,0): C(4,1) Manhattan 4 pero ruta 1+3+3+... (rodea por y=3) = 8;
    // C(0,4) Manhattan 5 y ruta 5.
    const auto t = chooseTarget(g, {1, 0}, Tile::Charge);
    CHECK(t.has_value());
    CHECK_EQ(*t, (Cell{0, 4}));
}

TEST_CASE("chooseTarget desempata en orden fila-major") {
    const auto g = gridFrom({
        "..D..",
        ".....",
        "D...D",
    });
    // Desde (2,1): D(2,0) distancia 1; D(0,2) y D(4,2) distancia 3.
    CHECK_EQ(*chooseTarget(g, {2, 1}, Tile::Delivery), (Cell{2, 0}));
    const auto g2 = gridFrom({
        ".....",
        ".....",
        "D...D",
    });
    // Empate exacto (3 y 3): gana menor y, luego menor x -> (0,2).
    CHECK_EQ(*chooseTarget(g2, {2, 1}, Tile::Delivery), (Cell{0, 2}));
    const auto g3 = gridFrom({
        "....P",
        ".....",
        "P....",
    });
    // Empate (3 y 3) entre (4,0) y (0,2): gana menor y -> (4,0).
    CHECK_EQ(*chooseTarget(g3, {2, 1}, Tile::Pickup), (Cell{4, 0}));
}

TEST_CASE("chooseTarget ignora destinos inalcanzables") {
    const auto g = gridFrom({
        ".SSS....C",
        ".SCS.....",
        ".SSS.....",
        ".........",
    });
    // C(2,1) esta encerrado; debe elegir C(8,0) aunque este mas lejos.
    CHECK_EQ(*chooseTarget(g, {0, 1}, Tile::Charge), (Cell{8, 0}));
}

TEST_CASE("chooseTarget devuelve nullopt sin destinos alcanzables") {
    const auto g = gridFrom({"..#C", "..#."});
    CHECK(!chooseTarget(g, {0, 0}, Tile::Charge).has_value());
    CHECK(!chooseTarget(g, {0, 0}, Tile::Delivery).has_value());   // no existe el tipo
    CHECK(!chooseTarget(g, {0, 0}, Tile::Shelf).has_value());      // estantes no transitables
    CHECK(!chooseTarget(g, {2, 0}, Tile::Charge).has_value());     // origen no transitable
    CHECK(!chooseTarget(warehouse::Grid{}, {0, 0}, Tile::Charge).has_value());
}

TEST_CASE("chooseTarget desde una celda del tipo buscado la devuelve") {
    const auto g = gridFrom({"C...C"});
    CHECK_EQ(*chooseTarget(g, {4, 0}, Tile::Charge), (Cell{4, 0}));
}

TEST_CASE("chooseTarget en el mapa del almacen es determinista") {
    const auto g = gridFrom(fixtures::warehouseRows());
    // Robot en (3,14): Charge (1,12) a 4 pasos frente a (1,2).
    CHECK_EQ(*chooseTarget(g, {3, 14}, Tile::Charge), (Cell{1, 12}));
    // Desde (16,14): Delivery (18,12) a 4 pasos.
    CHECK_EQ(*chooseTarget(g, {16, 14}, Tile::Delivery), (Cell{18, 12}));
    for (int i = 0; i < 10; ++i) CHECK_EQ(*chooseTarget(g, {9, 7}, Tile::Pickup), *chooseTarget(g, {9, 7}, Tile::Pickup));
}

TEST_MAIN()
