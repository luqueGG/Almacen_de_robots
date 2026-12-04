#include "engine_impl.hpp"

#include <fstream>
#include <iomanip>
#include <locale>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "warehouse/enum_names.hpp"

namespace warehouse {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

json cellJson(Cell cell) { return {{"x", cell.x}, {"y", cell.y}}; }
json orderJson(const Order& order) { return {{"id", order.id}, {"sku", order.sku}}; }

std::string csv(std::string_view field) {
    if (field.find_first_of(",\"\r\n") == std::string_view::npos) return std::string(field);
    std::string quoted = "\"";
    for (const char character : field) {
        if (character == '"') quoted += '"';
        quoted += character;
    }
    quoted += '"';
    return quoted;
}

class ExportDirectory {
public:
    explicit ExportDirectory(const fs::path& destination) : destination_(destination) {
        fs::create_directories(destination_);
        const auto now = concurrency::Clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 100; ++attempt) {
            staging_ = destination_ / (".warehouse-" + std::to_string(now) + "-" + std::to_string(attempt));
            if (fs::create_directory(staging_)) return;
        }
        throw std::runtime_error("no se pudo crear un directorio temporal en " + destination_.string());
    }

    ~ExportDirectory() {
        std::error_code ignored;
        fs::remove_all(staging_, ignored);
    }

    template<class Write>
    void write(const char* name, Write writer) const {
        const auto file = staging_ / name;
        std::ofstream output;
        output.exceptions(std::ios::badbit | std::ios::failbit);
        try {
            output.open(file, std::ios::binary);
            output.imbue(std::locale::classic());
            writer(output);
            output.close();
        } catch (const std::ios_base::failure& error) {
            throw std::runtime_error("error al escribir " + file.string() + ": " + error.what());
        }
    }

    void publish() const {
        for (const auto* name : {"inventory.json", "snapshot.json", "metrics.csv", "events.csv"}) {
            fs::rename(staging_ / name, destination_ / name);
        }
    }

private:
    fs::path destination_;
    fs::path staging_;
};

struct Export {
    Snapshot snapshot;
    std::vector<Order> pending;
    std::vector<std::pair<int, Order>> inFlight;
    std::vector<concurrency::Event> events;
    std::string diagnostic;
};

void writeExport(const fs::path& directory, const Export& data) {
    const auto& snapshot = data.snapshot;
    const auto& metrics = snapshot.metrics;
    const double throughput = metrics.elapsedMs == 0 ? 0.0 :
        static_cast<double>(metrics.completed) * 1000.0 / static_cast<double>(metrics.elapsedMs);
    const auto mode = syncModeName(snapshot.mode);

    json inventory = json::array();
    for (const auto& item : snapshot.inventory) {
        inventory.push_back({{"sku", item.sku}, {"pickup", cellJson(item.pickup)}, {"stock", item.stock}});
    }
    json grid = {{"width", snapshot.grid.width}, {"height", snapshot.grid.height}, {"cells", json::array()}};
    for (const auto tile : snapshot.grid.cells) grid["cells"].push_back(tileName(tile));
    json robots = json::array();
    for (const auto& robot : snapshot.robots) {
        json route = json::array();
        for (const auto cell : robot.route) route.push_back(cellJson(cell));
        robots.push_back({{"id", robot.id}, {"position", cellJson(robot.position)},
            {"state", robotStateName(robot.state)}, {"battery", robot.battery},
            {"order_id", robot.orderId}, {"carrying", robot.carrying}, {"route", std::move(route)}});
    }
    json pending = json::array();
    for (const auto& order : data.pending) pending.push_back(orderJson(order));
    json inFlight = json::array();
    for (const auto& [robot, order] : data.inFlight) {
        auto item = orderJson(order);
        item["robot_id"] = robot;
        item["carrying"] = snapshot.robots[static_cast<std::size_t>(robot)].carrying;
        inFlight.push_back(std::move(item));
    }

    const ExportDirectory files(directory);
    files.write("inventory.json", [&](auto& out) { out << json{{"inventory", inventory}}.dump(2) << '\n'; });
    files.write("snapshot.json", [&](auto& out) {
        out << json{{"grid", std::move(grid)}, {"robots", std::move(robots)},
            {"inventory", std::move(inventory)}, {"pending", std::move(pending)},
            {"in_flight", std::move(inFlight)}, {"running", snapshot.running},
            {"paused", snapshot.paused}, {"mode", mode}, {"diagnostic", data.diagnostic},
            {"event_sequence", data.events.empty() ? 0 : data.events.back().sequence},
            {"metrics", {{"submitted", metrics.submitted}, {"completed", metrics.completed},
                         {"rejected", metrics.rejected}, {"pending", metrics.pending},
                         {"in_flight", metrics.inFlight}, {"moves", metrics.moves},
                         {"blocked_moves", metrics.blockedMoves}, {"deadlocks", metrics.deadlocks},
                         {"wait_ns", metrics.waitNs}, {"lock_wait_ns", metrics.lockWaitNs},
                         {"elapsed_ms", metrics.elapsedMs}, {"throughput_per_sec", throughput}}}}.dump(2) << '\n';
    });
    files.write("metrics.csv", [&](auto& out) {
        out << "mode,robots,elapsed_ms,submitted,completed,rejected,pending,in_flight,moves,"
               "blocked_moves,deadlocks,wait_ns,lock_wait_ns,throughput_per_sec\n"
            << mode << ',' << snapshot.robots.size() << ',' << metrics.elapsedMs << ',' << metrics.submitted
            << ',' << metrics.completed << ',' << metrics.rejected << ',' << metrics.pending << ','
            << metrics.inFlight << ',' << metrics.moves << ',' << metrics.blockedMoves << ','
            << metrics.deadlocks << ',' << metrics.waitNs << ',' << metrics.lockWaitNs << ','
            << std::setprecision(12) << throughput << '\n';
    });
    files.write("events.csv", [&](auto& out) {
        out << "sequence,time_ns,robot_id,order_id,type,detail\n";
        for (const auto& event : data.events) {
            out << event.sequence << ',' << event.timeNs << ',' << event.robot << ',' << event.order
                << ',' << event.type << ',' << csv(event.detail) << '\n';
        }
    });
    files.publish();
}

} // namespace

void Engine::Impl::save(const std::filesystem::path& directory) const {
    std::lock_guard writer(persistence);
    Export data;
    {
        std::unique_lock gate(snapshotGate);
        std::lock_guard lock(state);
        data.snapshot = copySnapshot();
        data.pending = orders.copy();
        for (const auto& robot : robots) {
            if (robot.order) data.inFlight.emplace_back(robot.view.id, *robot.order);
        }
        data.events = messages.copy();
        data.diagnostic = failureMessage;
    }
    writeExport(directory, data);
}

void Engine::saveResults(const std::filesystem::path& directory) const { impl_->save(directory); }

} // namespace warehouse
