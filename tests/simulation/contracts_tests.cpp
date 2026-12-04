// Comprueba que los contratos compilan tal cual y conservan sus valores por
// defecto. engine.hpp se incluye solo para verificar que es autocontenido:
// esta prueba NO enlaza simbolos de Engine (pertenecen a la fase 2).
#include <type_traits>

#include "test_support.hpp"
#include "warehouse/contracts.hpp"
#include "warehouse/engine.hpp"
#include "warehouse/enum_names.hpp"

using namespace warehouse;

static_assert(std::is_copy_constructible_v<Snapshot>);
static_assert(std::is_copy_constructible_v<Config>);
static_assert(!std::is_copy_constructible_v<Engine>);
static_assert(!std::is_copy_assignable_v<Engine>);
static_assert(std::tuple_size_v<decltype(Config{}.starts)> == 4);

TEST_CASE("valores por defecto del contrato") {
    const RobotView r{};
    CHECK_EQ(r.battery, 100);
    CHECK(r.state == RobotState::Idle);
    CHECK_EQ(r.orderId, std::uint64_t{0});
    CHECK(!r.carrying);
    const Config c{};
    CHECK_EQ(c.stepMs, 150);
    CHECK_EQ(c.chargeMs, 1000);
    CHECK(c.mode == SyncMode::Mutex);
    const Snapshot s{};
    CHECK(!s.running);
    CHECK(!s.paused);
    CHECK_EQ(s.metrics.submitted, std::uint64_t{0});
}

TEST_CASE("igualdad por defecto de Cell") {
    CHECK((Cell{1, 2} == Cell{1, 2}));
    CHECK(!(Cell{1, 2} == Cell{2, 1}));
}

TEST_CASE("nombres de enums ida y vuelta") {
    for (Tile t : {Tile::Floor, Tile::Shelf, Tile::Pickup, Tile::Charge, Tile::Delivery, Tile::Wall}) {
        CHECK(tileFromName(tileName(t)) == t);
    }
    CHECK(!tileFromName("floor").has_value());   // sensible a mayusculas
    CHECK(syncModeFromName("mutex") == SyncMode::Mutex);
    CHECK(syncModeFromName("spinlock") == SyncMode::Spinlock);
    CHECK(!syncModeFromName("Mutex").has_value());
    CHECK_EQ(syncModeName(SyncMode::Spinlock), std::string_view{"spinlock"});
    CHECK_EQ(robotStateName(RobotState::Charging), std::string_view{"Charging"});
}

TEST_MAIN()
