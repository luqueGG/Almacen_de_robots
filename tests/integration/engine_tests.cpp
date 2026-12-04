#include <algorithm>
#include <fstream>
#include <future>
#include <map>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "test_support.hpp"
#include "warehouse/config_io.hpp"
#include "warehouse/engine.hpp"
#include "warehouse/geometry.hpp"

using namespace warehouse;
using namespace std::chrono_literals;
using nlohmann::json;
namespace fs = std::filesystem;

namespace {

Config sample() {
    auto config = loadConfig(fs::path(WAREHOUSE_SOURCE_DIR) / "data/warehouse.json");
    config.stepMs = 3;
    config.chargeMs = 24;
    return config;
}

Config corridor(bool sidePocket) {
    Config config;
    config.grid = {12, 3, std::vector<Tile>(36, Tile::Wall)};
    for (std::size_t x = 0; x < 12; ++x) config.grid.cells[12 + x] = Tile::Floor;
    config.grid.cells[12] = config.grid.cells[13] = Tile::Delivery;
    config.grid.cells[14] = config.grid.cells[15] = Tile::Charge;
    config.grid.cells[21] = config.grid.cells[23] = Tile::Pickup;
    if (sidePocket) config.grid.cells[32] = Tile::Floor;
    config.starts = {{{5, 1}, {6, 1}, {7, 1}, {8, 1}}};
    config.inventory = {{"A", {9, 1}, 4}, {"B", {11, 1}, 4}};
    config.orders = {{1, "A"}, {2, "A"}, {3, "A"}, {4, "A"}};
    config.stepMs = 12;
    config.chargeMs = 20;
    return config;
}

Config impossibleOrder() {
    auto config = corridor(false);
    config.grid = {135, 2, std::vector<Tile>(270, Tile::Floor)};
    config.grid.cells[5] = config.grid.cells[6] = Tile::Charge;
    config.grid.cells[7] = config.grid.cells[8] = Tile::Delivery;
    config.grid.cells[124] = config.grid.cells[125] = Tile::Pickup;
    config.inventory = {{"A", {124, 0}, 4}, {"B", {125, 0}, 4}};
    config.orders = {{1, "A"}};
    return config;
}

void invariant(const Snapshot& state) {
    const auto& metrics = state.metrics;
    CHECK_EQ(metrics.submitted, metrics.completed + metrics.rejected + metrics.pending + metrics.inFlight);
    CHECK_EQ(state.robots.size(), 4U);
    std::size_t inFlight = 0;
    std::set<std::pair<int, int>> positions;
    std::set<std::uint64_t> ids;
    for (std::size_t id = 0; id < state.robots.size(); ++id) {
        const auto& robot = state.robots[id];
        CHECK_EQ(robot.id, static_cast<int>(id));
        CHECK(walkable(state.grid, robot.position));
        CHECK(positions.emplace(robot.position.x, robot.position.y).second);
        CHECK(robot.battery >= 0 && robot.battery <= 100);
        if (robot.orderId) {
            ++inFlight;
            CHECK(ids.insert(robot.orderId).second);
        }
        CHECK(!robot.carrying || robot.orderId != 0);
        auto position = robot.position;
        for (const Cell step : robot.route) {
            CHECK_EQ(manhattan(position, step), 1);
            position = step;
        }
    }
    CHECK_EQ(metrics.inFlight, inFlight);
    for (const auto& product : state.inventory) CHECK(product.stock >= 0);
}

template<class Predicate>
Snapshot await(Engine& engine, Predicate ready, std::chrono::milliseconds timeout = 4s) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
        const auto state = engine.snapshot();
        invariant(state);
        if (ready(state)) return state;
        if (!state.running) engine.stop(); // Propagate the worker diagnostic.
        if (std::chrono::steady_clock::now() >= deadline) {
            throw testing::Failure("tiempo de espera agotado al observar el estado");
        }
        std::this_thread::sleep_for(1ms);
    }
}

fs::path output(const std::string& name) {
    const auto path = fs::path(WAREHOUSE_TEST_TMP) / name;
    fs::remove_all(path);
    return path;
}

json readJson(const fs::path& file) {
    std::ifstream input(file);
    CHECK(input.good());
    return json::parse(input);
}

std::string content(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    CHECK(input.good());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void audit(const Config& config, const fs::path& directory, bool expectCharge) {
    const auto saved = readJson(directory / "snapshot.json");
    std::map<std::string, int> stock;
    for (const auto& product : config.inventory) stock[product.sku] = product.stock;
    for (const auto& item : saved["inventory"]) stock[item["sku"].get<std::string>()] -= item["stock"].get<int>();
    for (const auto& item : saved["in_flight"]) {
        if (item["carrying"] == true) --stock[item["sku"].get<std::string>()];
    }
    std::ifstream input(directory / "events.csv");
    std::string line;
    CHECK(std::getline(input, line));
    CHECK_EQ(line, "sequence,time_ns,robot_id,order_id,type,detail");
    std::map<std::string, std::set<std::string>> occupied;
    std::uint64_t seq = 0, time = 0, lastAssigned = 0;
    int charges = 0;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        std::string fields[6];
        for (int column = 0; column < 5; ++column) CHECK(std::getline(row, fields[column], ','));
        std::getline(row, fields[5]);
        CHECK_EQ(std::stoull(fields[0]), ++seq);
        const auto observed = static_cast<std::uint64_t>(std::stoull(fields[1]));
        CHECK(observed >= time);
        time = observed;
        if (fields[4] == "assigned") CHECK_EQ(std::stoull(fields[3]), ++lastAssigned);
        if (fields[4] == "delivered") --stock[fields[5]];
        if (fields[4] == "charge_end") ++charges;
        if (fields[4].starts_with("reserve_")) {
            auto& stations = occupied[fields[4].substr(8)];
            CHECK(stations.insert(fields[5]).second);
            CHECK(stations.size() <= 2);
        }
        if (fields[4].starts_with("release_")) {
            CHECK_EQ(occupied[fields[4].substr(8)].erase(fields[5]), 1U);
        }
    }
    for (const auto& [sku, remainder] : stock) CHECK_EQ(remainder, 0);
    for (const auto& [kind, stations] : occupied) CHECK(stations.empty());
    if (expectCharge) CHECK(charges > 0);
    CHECK_EQ(saved["event_sequence"].get<std::uint64_t>(), seq);
}

} // namespace

TEST_CASE("ambos modos completan el mapa real y conservan stock, pedidos y reservas") {
    for (const auto mode : {SyncMode::Mutex, SyncMode::Spinlock}) {
        auto config = sample();
        config.mode = mode;
        Engine engine(config);
        invariant(engine.snapshot());
        engine.start();
        engine.start();
        CHECK(!engine.submit({1, config.inventory.front().sku}));
        CHECK(!engine.submit({700, "desconocido"}));
        CHECK(!engine.submit({0, config.inventory.front().sku}));
        const auto state = await(engine, [](const Snapshot& value) {
            return value.metrics.completed + value.metrics.rejected == 16;
        });
        CHECK_EQ(state.metrics.completed, 14U);
        CHECK_EQ(state.metrics.rejected, 2U);
        engine.stop();
        engine.stop();
        CHECK(!engine.submit({700, config.inventory.front().sku}));
        const auto directory = output(mode == SyncMode::Mutex ? "mutex" : "spinlock");
        engine.saveResults(directory);
        audit(config, directory, true);
    }
}

TEST_CASE("pausa estable admite pedidos y stop preserva carga y pendientes") {
    auto config = sample();
    config.stepMs = 8;
    for (std::uint64_t id = 17; id <= 32; ++id) config.orders.push_back({id, config.inventory.front().sku});
    Engine engine(config);
    engine.start();
    await(engine, [](const Snapshot& state) {
        return std::ranges::any_of(state.robots, [](const RobotView& robot) { return robot.carrying; });
    });
    engine.pause();
    const auto before = engine.snapshot();
    CHECK(before.running && before.paused);
    CHECK(engine.submit({33, config.inventory.front().sku}));
    CHECK(!engine.submit({33, config.inventory.front().sku}));
    const auto directory = output("paused");
    auto a = std::async(std::launch::async, [&] { engine.saveResults(directory); });
    auto b = std::async(std::launch::async, [&] { engine.saveResults(directory); });
    a.get();
    b.get();
    const auto during = engine.snapshot();
    CHECK_EQ(during.metrics.moves, before.metrics.moves);
    CHECK_EQ(during.metrics.elapsedMs, before.metrics.elapsedMs);
    CHECK_EQ(during.metrics.pending, before.metrics.pending + 1);
    CHECK_EQ(during.metrics.inFlight, before.metrics.inFlight);
    for (std::size_t id = 0; id < 4; ++id) {
        CHECK_EQ(during.robots[id].position, before.robots[id].position);
        CHECK_EQ(during.robots[id].battery, before.robots[id].battery);
        CHECK(during.robots[id].route == before.robots[id].route);
    }
    engine.resume();
    await(engine, [&](const Snapshot& state) { return state.metrics.moves > during.metrics.moves; });
    engine.pause();
    engine.stop();
    const auto final = engine.snapshot();
    invariant(final);
    CHECK(final.metrics.pending > 0);
    CHECK(std::ranges::any_of(final.robots, [](const RobotView& robot) { return robot.carrying; }));
    CHECK(!final.running && !final.paused);
    CHECK(std::ranges::all_of(final.robots, [](const RobotView& robot) { return robot.state == RobotState::Stopped; }));
    engine.saveResults(directory);
    audit(config, directory, false);
}

TEST_CASE("pausa repetida y destructor despiertan a cuatro robots ociosos") {
    auto config = sample();
    config.orders.clear();
    Engine engine(config);
    engine.start();
    for (int count = 0; count < 10; ++count) {
        engine.pause();
        CHECK(engine.snapshot().paused);
        engine.resume();
    }
    engine.pause();
    {
        Engine replacement(config);
        CHECK(!replacement.snapshot().running);
        replacement.start();
    }
}

TEST_CASE("detener durante recarga larga devuelve permisos y congela bateria") {
    auto config = sample();
    config.chargeMs = 5000;
    Engine engine(config);
    engine.start();
    await(engine, [](const Snapshot& state) {
        return std::ranges::any_of(state.robots, [](const RobotView& robot) { return robot.state == RobotState::Charging; });
    });
    engine.pause();
    const auto paused = engine.snapshot();
    const auto start = std::chrono::steady_clock::now();
    engine.stop();
    CHECK(std::chrono::steady_clock::now() - start < 1s);
    const auto stopped = engine.snapshot();
    for (std::size_t id = 0; id < 4; ++id) CHECK_EQ(paused.robots[id].battery, stopped.robots[id].battery);
    const auto directory = output("stopped-charge");
    engine.saveResults(directory);
    audit(config, directory, false);
}

TEST_CASE("un pasillo con un hueco permite detectar un ciclo y desviarse fisicamente") {
    auto config = corridor(true);
    Engine engine(config);
    engine.start();
    await(engine, [](const Snapshot& state) {
        return state.metrics.deadlocks > 0 && std::ranges::any_of(state.robots, [](const RobotView& robot) {
            return robot.position == Cell{8, 2};
        });
    });
    engine.stop();
    const auto directory = output("detour");
    engine.saveResults(directory);
    const auto events = content(directory / "events.csv");
    CHECK(events.find(",cycle,") != std::string::npos);
    CHECK(events.find(",recovered,") != std::string::npos);
}

TEST_CASE("pasillo irresoluble se detiene con diagnostico y conserva el pedido en transito") {
    auto config = corridor(false);
    Engine engine(config);
    engine.start();
    const auto snapshot = await(engine, [](const Snapshot& state) { return !state.running; });
    CHECK(snapshot.metrics.deadlocks >= 1);
    bool reported = false;
    try { engine.stop(); }
    catch (const std::runtime_error& error) {
        reported = std::string_view(error.what()).find("sin progreso") != std::string_view::npos;
    }
    CHECK(reported);
    const auto directory = output("watchdog");
    engine.saveResults(directory);
    audit(config, directory, false);
    CHECK(std::ranges::any_of(engine.snapshot().robots, [](const RobotView& robot) { return robot.carrying; }));
    CHECK(content(directory / "events.csv").find(",error,") != std::string::npos);
}

TEST_CASE("pedido fuera de autonomia se rechaza sin descontar inventario") {
    auto config = impossibleOrder();
    Engine engine(config);
    engine.start();
    await(engine, [](const Snapshot& state) { return state.metrics.rejected == 1; });
    engine.stop();
    CHECK_EQ(engine.snapshot().inventory[0].stock, 4);
}

TEST_CASE("CSV escapa comas, comillas y saltos del SKU y la salida falla para un archivo") {
    auto config = sample();
    config.inventory.front().sku = "A,\"B\"\nC";
    config.orders = {{1, config.inventory.front().sku}};
    Engine engine(config);
    engine.start();
    await(engine, [](const Snapshot& state) { return state.metrics.completed == 1; });
    engine.stop();
    const auto directory = output("escape");
    engine.saveResults(directory);
    CHECK(content(directory / "events.csv").find("\"A,\"\"B\"\"\nC\"") != std::string::npos);
    bool reported = false;
    try { engine.saveResults(directory / "metrics.csv"); }
    catch (const fs::filesystem_error&) { reported = true; }
    CHECK(reported);
}

TEST_MAIN()
