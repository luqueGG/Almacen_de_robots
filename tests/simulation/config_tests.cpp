#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "test_support.hpp"
#include "warehouse/config_io.hpp"
#include "warehouse/geometry.hpp"

#ifndef WAREHOUSE_SOURCE_DIR
#error "WAREHOUSE_SOURCE_DIR debe definirse desde CMake"
#endif

using namespace warehouse;
using nlohmann::json;

namespace {

const std::filesystem::path kConfig = std::filesystem::path(WAREHOUSE_SOURCE_DIR) / "data" / "warehouse.json";

json baseDoc() {
    std::ifstream in(kConfig);
    return json::parse(in);
}

// Aplica una mutacion al JSON valido y espera ConfigError cuyo mensaje
// contenga `needle`.
void expectRejected(const std::function<void(json&)>& mutate, const std::string& needle) {
    json doc = baseDoc();
    mutate(doc);
    try {
        (void)parseConfigJson(doc.dump());
    } catch (const ConfigError& e) {
        const std::string msg = e.what();
        if (msg.find(needle) == std::string::npos) {
            throw testing::Failure("mensaje inesperado: '" + msg + "' (se esperaba '" + needle + "')");
        }
        return;
    }
    throw testing::Failure("se esperaba ConfigError con '" + needle + "'");
}

std::size_t cellIndex(int x, int y) { return static_cast<std::size_t>(y * 20 + x); }

} // namespace

TEST_CASE("data/warehouse.json es valido y cumple las reglas del mundo") {
    const Config c = readConfigFile(kConfig);
    CHECK_EQ(c.grid.width, 20);
    CHECK_EQ(c.grid.height, 16);
    CHECK_EQ(c.grid.cells.size(), std::size_t{320});
    CHECK(validateConfig(c).empty());
    int charge = 0, delivery = 0, pickup = 0;
    for (Tile t : c.grid.cells) {
        charge += t == Tile::Charge;
        delivery += t == Tile::Delivery;
        pickup += t == Tile::Pickup;
    }
    CHECK(charge >= 2);
    CHECK(delivery >= 2);
    CHECK(pickup >= 2);
    for (const Cell s : c.starts) CHECK(walkable(c.grid, s));
    CHECK(!c.inventory.empty());
    CHECK(!c.orders.empty());
    CHECK_EQ(c.stepMs, 150);
    CHECK_EQ(c.chargeMs, 1000);
    CHECK(c.mode == SyncMode::Mutex);
}

TEST_CASE("el mapa ofrece pasillos alternativos (sin callejones obligatorios)") {
    // Bloquear cualquier celda de un pasillo no debe desconectar estaciones:
    // para cada celda libre, el resto de estaciones sigue alcanzable.
    const Config c = readConfigFile(kConfig);
    std::vector<Cell> stations;
    for (int y = 0; y < c.grid.height; ++y)
        for (int x = 0; x < c.grid.width; ++x) {
            const Tile t = c.grid.cells[cellIndex(x, y)];
            if (t == Tile::Charge || t == Tile::Delivery || t == Tile::Pickup) stations.push_back({x, y});
        }
    for (int y = 0; y < c.grid.height; ++y) {
        for (int x = 0; x < c.grid.width; ++x) {
            const Cell b{x, y};
            if (c.grid.cells[cellIndex(x, y)] != Tile::Floor) continue;
            for (const Cell a : stations) {
                for (const Cell t : stations) {
                    if (a == t) continue;
                    CHECK(findPath(c.grid, a, t, {b}).has_value());
                }
            }
        }
    }
}

TEST_CASE("cada pickup del inventario esta junto a un estante") {
    const Config c = readConfigFile(kConfig);
    for (const Product& p : c.inventory) {
        bool adjacent = false;
        for (const Cell d : {Cell{0, -1}, Cell{-1, 0}, Cell{1, 0}, Cell{0, 1}}) {
            const Cell n{p.pickup.x + d.x, p.pickup.y + d.y};
            if (inBounds(c.grid, n) && c.grid.cells[cellIndex(n.x, n.y)] == Tile::Shelf) adjacent = true;
        }
        CHECK(adjacent);
    }
}

TEST_CASE("JSON mal formado o tipos incorrectos") {
    bool thrown = false;
    try { (void)parseConfigJson("{ no es json"); } catch (const ConfigError&) { thrown = true; }
    CHECK(thrown);
    expectRejected([](json& d) { d.erase("width"); }, "width");
    expectRejected([](json& d) { d["stepMs"] = "rapido"; }, "stepMs");
    expectRejected([](json& d) { d["cells"][0] = "Lava"; }, "Tile desconocido");
    expectRejected([](json& d) { d["mode"] = "semaforo"; }, "mode");
    expectRejected([](json& d) { d["starts"].erase(0); }, "exactamente 4");
}

TEST_CASE("tamano de cuadricula inconsistente") {
    expectRejected([](json& d) { d["width"] = 21; }, "width*height");
    expectRejected([](json& d) { d["height"] = 0; }, "positivos");
}

TEST_CASE("rangos de enteros en dimensiones, cantidades e ID") {
    const auto maxId = std::numeric_limits<std::uint64_t>::max();
    expectRejected([&](json& d) { d["inventory"][0]["stock"] = maxId; }, "fuera de rango");
    expectRejected([](json& d) {
        d["width"] = std::numeric_limits<int>::max();
        d["height"] = std::numeric_limits<int>::max();
    }, "width*height");
    auto doc = baseDoc();
    doc["orders"][0]["id"] = maxId;
    CHECK_EQ(parseConfigJson(doc.dump()).orders.front().id, maxId);
}

TEST_CASE("starts fuera de limites, no transitables o repetidos") {
    expectRejected([](json& d) { d["starts"][0] = {{"x", 50}, {"y", 1}}; }, "fuera de limites");
    expectRejected([](json& d) { d["starts"][0] = {{"x", 0}, {"y", 0}}; }, "no es transitable");
    expectRejected([](json& d) { d["starts"][1] = d["starts"][0]; }, "repetido");
}

TEST_CASE("estaciones insuficientes") {
    expectRejected([](json& d) {
        for (auto& c : d["cells"]) if (c == "Charge") c = "Floor";
        d["cells"][cellIndex(1, 2)] = "Charge";
    }, "Charge");
    expectRejected([](json& d) {
        for (auto& c : d["cells"]) if (c == "Delivery") c = "Floor";
    }, "Delivery");
}

TEST_CASE("inventario invalido") {
    expectRejected([](json& d) { d["inventory"][0]["sku"] = ""; }, "sku vacio");
    expectRejected([](json& d) { d["inventory"][1]["sku"] = d["inventory"][0]["sku"]; }, "duplicado");
    expectRejected([](json& d) { d["inventory"][0]["stock"] = -1; }, "stock negativo");
    expectRejected([](json& d) { d["inventory"][0]["pickup"] = {{"x", 1}, {"y", 1}}; }, "no es una celda Pickup");
}

TEST_CASE("pedidos invalidos") {
    expectRejected([](json& d) { d["orders"][0]["id"] = 0; }, "positivo");
    expectRejected([](json& d) { d["orders"][1]["id"] = d["orders"][0]["id"]; }, "duplicado");
    expectRejected([](json& d) { d["orders"][0]["sku"] = "NOEXISTE"; }, "desconocido");
}

TEST_CASE("tiempos invalidos") {
    expectRejected([](json& d) { d["stepMs"] = 0; }, "stepMs");
    expectRejected([](json& d) { d["chargeMs"] = -5; }, "chargeMs");
}

TEST_CASE("estacion inalcanzable") {
    expectRejected([](json& d) {
        // Encerrar el Charge (1,2) con estantes.
        d["cells"][cellIndex(1, 1)] = "Shelf";
        d["cells"][cellIndex(2, 2)] = "Shelf";
        d["cells"][cellIndex(1, 3)] = "Shelf";
    }, "no es alcanzable");
}

TEST_CASE("archivo inexistente") {
    bool thrown = false;
    try { (void)readConfigFile("no/existe.json"); } catch (const ConfigError& e) {
        thrown = std::string(e.what()).find("no se pudo abrir") != std::string::npos;
    }
    CHECK(thrown);
}

TEST_MAIN()
