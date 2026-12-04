#include "engine_impl.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include "warehouse/geometry.hpp"
#include "warehouse/robot_logic.hpp"

namespace warehouse {
namespace {

constexpr int unreachable = std::numeric_limits<int>::max() / 4;
constexpr std::array<Cell, 4> directions{{{0, -1}, {-1, 0}, {1, 0}, {0, 1}}};

int distance(const Grid& grid, Cell from, Cell to) {
    const auto route = findPath(grid, from, to);
    return route ? static_cast<int>(route->size()) : unreachable;
}

} // namespace

std::size_t Engine::Impl::index(Cell cell) const {
    return static_cast<std::size_t>(cell.y) * static_cast<std::size_t>(config.grid.width) +
           static_cast<std::size_t>(cell.x);
}

void Engine::Impl::mapStations() {
    const auto& grid = config.grid;
    for (int y = 0; y < grid.height; ++y) {
        for (int x = 0; x < grid.width; ++x) {
            const Cell position{x, y};
            switch (grid.cells[index(position)]) {
            case Tile::Charge: chargeCells.push_back(position); break;
            case Tile::Delivery: deliveryCells.push_back(position); break;
            default: break;
            }
        }
    }
    chargeDistances.resize(grid.cells.size(), unreachable);
    for (int y = 0; y < grid.height; ++y) {
        for (int x = 0; x < grid.width; ++x) {
            const Cell position{x, y};
            if (!walkable(grid, position)) continue;
            auto& nearest = chargeDistances[index(position)];
            for (const Cell station : chargeCells) nearest = std::min(nearest, distance(grid, position, station));
        }
    }
}

int Engine::Impl::chargeDistance(Cell position) const {
    return chargeDistances[index(position)];
}

int Engine::Impl::deliveryBudget(Cell pickup) const {
    int best = unreachable;
    for (const Cell delivery : deliveryCells) {
        best = std::min(best, distance(config.grid, pickup, delivery) + chargeDistance(delivery) + 3);
    }
    return best;
}

int Engine::Impl::cellOwner(Cell cell, int except) const {
    for (const auto& robot : robots) {
        if (robot.view.id != except && (robot.view.position == cell || robot.station == cell)) {
            return robot.view.id;
        }
    }
    return -1;
}

std::vector<Cell> Engine::Impl::obstacles(int id) const {
    std::vector<Cell> blocked;
    for (const auto& robot : robots) {
        if (robot.view.id == id) continue;
        blocked.push_back(robot.view.position);
        if (robot.station) blocked.push_back(*robot.station);
    }
    return blocked;
}

bool Engine::Impl::move(int id, Cell from, const std::vector<Cell>& route, RobotState phase,
                        std::optional<Cell> requiredStation, bool escaping) {
    std::shared_lock gate(snapshotGate);
    std::lock_guard lock(state);
    auto& robot = at(id);
    if (!running || paused || robot.view.position != from || robot.view.battery == 0) return false;
    const Cell next = route.front();
    if ((requiredStation && robot.station != requiredStation) ||
        (escaping ? robot.detour != next : robot.detour.has_value())) return false;
    if (cellOwner(next, id) >= 0 || manhattan(next, from) != 1 || !walkable(config.grid, next)) return false;
    robot.view.route.assign(std::next(route.begin()), route.end());
    robot.view.position = next;
    robot.view.battery = batteryAfterMove(robot.view.battery);
    robot.view.state = phase;
    robot.blocker = -1;
    if (cycleMask & (1U << id)) cycleMask = 0;
    robot.age = 0;
    ++robot.steps;
    moves.fetch_add(1, std::memory_order_relaxed);
    if (robot.station == from) releaseStation(robot);
    if (escaping) {
        robot.detour.reset();
        robot.relocate.store(false);
        event(id, "recovered", "desvio fisico a (" + std::to_string(next.x) + "," +
              std::to_string(next.y) + ")");
    }
    return true;
}

bool Engine::Impl::waitForResource(int id, Duration duration) {
    Duration began;
    {
        std::lock_guard lock(state);
        began = elapsed();
    }
    const bool proceed = delay(id, duration);
    std::lock_guard lock(state);
    waitNs.fetch_add(static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed() - began).count()),
        std::memory_order_relaxed);
    return proceed;
}

void Engine::Impl::watchdog(int id, Duration since, std::string_view activity, int steps) {
    const auto limit = std::chrono::milliseconds(std::max(500LL, 1LL * steps * config.stepMs + config.chargeMs));
    std::lock_guard lock(state);
    const auto taskLimit = std::chrono::milliseconds(2000LL + 500LL * config.stepMs + 4LL * config.chargeMs);
    const auto& robot = at(id);
    const auto now = elapsed();
    if (running && (now - since >= limit || (robot.order && now - robot.assignedAt >= taskLimit))) {
        const auto& view = robot.view;
        throw std::runtime_error("robot " + std::to_string(id) + ", pedido " +
            std::to_string(view.orderId) + ", sin progreso en " + std::string(activity) +
            " desde (" + std::to_string(view.position.x) + "," + std::to_string(view.position.y) + ")");
    }
}

void Engine::Impl::block(int id, int owner, RobotState phase, bool movement) {
    std::shared_lock gate(snapshotGate);
    std::lock_guard lock(state);
    if (!running || paused) return;
    auto& robot = at(id);
    robot.view.state = RobotState::Waiting;
    robot.blocker = owner;
    ++robot.age;
    if (movement) blockedMoves.fetch_add(1, std::memory_order_relaxed);
    if (robot.age == 1) {
        std::string detail = owner >= 0 ? "robot " + std::to_string(owner) : "sin paso libre";
        if (phase == RobotState::ToCharge) detail += " hacia recarga";
        event(id, movement ? "blocked" : "station_wait", std::move(detail));
    }
    resolveWaits(id);
}

void Engine::Impl::resolveWaits(int id) {
    unsigned seen = 0;
    unsigned cycle = 0;
    int cursor = id;
    while (cursor >= 0) {
        const unsigned bit = 1U << cursor;
        if (seen & bit) {
            int member = cursor;
            do {
                cycle |= 1U << member;
                member = at(member).blocker;
            } while (member != cursor);
            break;
        }
        seen |= bit;
        cursor = at(cursor).blocker;
    }
    if (cycle != 0 && cycle != cycleMask) {
        deadlocks.fetch_add(1, std::memory_order_relaxed);
        event(id, "cycle", "mascara de robots " + std::to_string(cycle));
        cycleMask = cycle;
    }
    if (yielding >= 0 || at(id).blocker < 0) return;
    const int owner = at(id).blocker;
    const auto& blocking = at(owner);
    const bool idleBlocker = !blocking.order && !blocking.station && blocking.view.state == RobotState::Idle;
    if (cycle == 0 && !idleBlocker) return;

    int victim = -1;
    std::optional<Cell> escape;
    for (const auto& candidate : robots) {
        const int current = candidate.view.id;
        if (idleBlocker ? current != owner : (cycle & (1U << current)) == 0) continue;
        if (victim >= 0 && (candidate.age > at(victim).age ||
                           (candidate.age == at(victim).age && current < victim))) continue;
        const auto from = candidate.view.position;
        for (const auto delta : directions) {
            const Cell next{from.x + delta.x, from.y + delta.y};
            if (!walkable(config.grid, next) || cellOwner(next, current) >= 0 ||
                config.grid.cells[index(next)] != Tile::Floor ||
                candidate.view.battery <= chargeDistance(next)) continue;
            victim = current;
            escape = next;
            break;
        }
    }
    if (victim < 0) return;
    int priority = id;
    if (!idleBlocker) {
        for (const auto& robot : robots) {
            if (robot.blocker == victim && (cycle & (1U << robot.view.id))) {
                priority = robot.view.id;
                break;
            }
        }
    }
    yielding = victim;
    beneficiary = priority;
    beneficiarySteps = at(priority).steps;
    yieldSince = elapsed();
    auto& displaced = at(victim);
    if (displaced.station != displaced.view.position) releaseStation(displaced);
    displaced.detour = escape;
    displaced.relocate.store(true);
    displaced.blocker = -1;
    orders.wake();
    event(victim, "yield", "cede el paso a robot " + std::to_string(priority));
}

bool Engine::Impl::recover(int id, RobotState phase) {
    Cell from;
    std::optional<Cell> target;
    {
        std::lock_guard lock(state);
        auto& robot = at(id);
        from = robot.view.position;
        target = robot.detour;
    }
    if (!target) return false;
    if (move(id, from, {*target}, phase, {}, true)) return true;
    std::lock_guard lock(state);
    auto& robot = at(id);
    if (!paused && robot.detour == target) {
        robot.detour.reset();
        robot.relocate.store(false);
        cycleMask = 0;
    }
    return true;
}

bool Engine::Impl::yieldingToAnother(int id) {
    std::lock_guard lock(state);
    if (yielding < 0) return false;
    if (elapsed() - yieldSince >= std::chrono::milliseconds(4LL * config.stepMs + 30) ||
        at(beneficiary).steps - beneficiarySteps >= 2) {
        yielding = beneficiary = -1;
        cycleMask = 0;
        return false;
    }
    return id == yielding && !at(id).detour;
}

Engine::Impl::Travel Engine::Impl::travel(int id, Cell destination, int reserve, bool station) {
    Duration since;
    {
        std::lock_guard lock(state);
        since = elapsed();
    }
    const auto phase = [&] {
        std::lock_guard lock(state);
        const auto& robot = at(id);
        if (station && config.grid.cells[index(destination)] == Tile::Charge) return RobotState::ToCharge;
        return robot.view.carrying ? RobotState::ToDelivery : RobotState::ToPickup;
    }();
    const auto pauseBetweenSteps = std::chrono::milliseconds(config.stepMs);
    int bestRemaining = unreachable;
    while (checkpoint(id)) {
        watchdog(id, since, "movimiento");
        if (recover(id, phase)) {
            if (!delay(id, pauseBetweenSteps)) break;
            continue;
        }
        if (yieldingToAnother(id)) {
            if (!waitForResource(id, pauseBetweenSteps)) break;
            continue;
        }
        Cell from;
        int battery;
        std::vector<Cell> blocked;
        {
            std::lock_guard lock(state);
            auto& robot = at(id);
            if (station && robot.station != destination) return Travel::LostStation;
            from = robot.view.position;
            battery = robot.view.battery;
            if (from == destination) {
                if (battery < reserve) return Travel::Battery;
                robot.view.state = phase;
                robot.blocker = -1;
                robot.age = 0;
                return Travel::Reached;
            }
            blocked = obstacles(id);
        }

        const auto nominal = findPath(config.grid, from, destination);
        if (!nominal || static_cast<int>(nominal->size()) + reserve > battery) return Travel::Battery;
        const int remaining = static_cast<int>(nominal->size());
        if (remaining < bestRemaining) {
            std::lock_guard lock(state);
            since = elapsed();
            bestRemaining = remaining;
        }
        auto alternate = blocked.empty() ? nominal : findPath(config.grid, from, destination, blocked);
        const auto& route = alternate && static_cast<int>(alternate->size()) + reserve <= battery
            ? *alternate : *nominal;
        if (move(id, from, route, phase, station ? std::optional{destination} : std::nullopt)) {
            if (!delay(id, pauseBetweenSteps)) break;
            continue;
        }
        int owner;
        {
            std::lock_guard lock(state);
            owner = cellOwner(nominal->front(), id);
            if (running && !paused) at(id).view.route = *nominal;
        }
        block(id, owner, phase);
        const auto backoff = std::clamp(pauseBetweenSteps / 4, std::chrono::milliseconds(1),
                                       std::chrono::milliseconds(25));
        if (!waitForResource(id, backoff + std::chrono::milliseconds(id))) break;
    }
    return Travel::Interrupted;
}

void Engine::Impl::releaseStation(Robot& robot) {
    const auto position = std::exchange(robot.station, std::nullopt);
    robot.permit.reset();
    if (!position) return;
    const auto tile = config.grid.cells[index(*position)];
    event(robot.view.id, tile == Tile::Charge ? "release_charge" : "release_delivery",
          std::to_string(position->x) + "," + std::to_string(position->y));
}

std::optional<Cell> Engine::Impl::reserveStation(int id, Tile type) {
    const bool charging = type == Tile::Charge;
    const auto phase = charging ? RobotState::ToCharge : RobotState::ToDelivery;
    Duration began;
    {
        std::lock_guard lock(state);
        began = elapsed();
    }
    std::vector<std::pair<int, Cell>> candidates;
    while (checkpoint(id)) {
        watchdog(id, began, charging ? "reserva de recarga" : "reserva de entrega", 120);
        if (recover(id, phase)) {
            candidates.clear();
            if (!delay(id, std::chrono::milliseconds(config.stepMs))) break;
            continue;
        }
        if (yieldingToAnother(id)) {
            if (!waitForResource(id, std::chrono::milliseconds(config.stepMs))) break;
            continue;
        }
        if (candidates.empty()) {
            Cell from;
            int battery;
            {
                std::lock_guard lock(state);
                from = at(id).view.position;
                battery = at(id).view.battery;
            }
            for (const auto position : charging ? chargeCells : deliveryCells) {
                const int steps = distance(config.grid, from, position);
                const int remaining = charging ? 0 : chargeDistance(position) + 2;
                if (steps + remaining <= battery) candidates.emplace_back(steps, position);
            }
            if (candidates.empty()) return std::nullopt;
            std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
                return a.first < b.first;
            });
        }
        int owner = -1;
        {
            concurrency::Permit permit(charging ? chargers : deliveries);
            std::shared_lock gate(snapshotGate);
            std::lock_guard lock(state);
            for (const auto& candidate : candidates) {
                const auto position = candidate.second;
                const int occupant = cellOwner(position, id);
                if (occupant >= 0) {
                    if (owner < 0) owner = occupant;
                    continue;
                }
                auto& robot = at(id);
                if (!permit || !running || paused || robot.detour) continue;
                robot.station = position;
                robot.permit.emplace(std::move(permit));
                robot.view.state = phase;
                robot.blocker = -1;
                robot.age = 0;
                event(id, charging ? "reserve_charge" : "reserve_delivery",
                      std::to_string(position.x) + "," + std::to_string(position.y));
                return position;
            }
        }
        block(id, owner, phase, false);
        const int retryMs = std::clamp(config.stepMs / 4, 5, 25);
        if (!waitForResource(id, std::chrono::milliseconds(retryMs + id))) break;
    }
    return std::nullopt;
}

bool Engine::Impl::leaveStation(int id) {
    Duration began;
    {
        std::lock_guard lock(state);
        began = elapsed();
    }
    while (checkpoint(id)) {
        watchdog(id, began, "salida de estacion");
        Cell from;
        RobotState phase;
        int battery;
        {
            std::lock_guard lock(state);
            auto& robot = at(id);
            from = robot.view.position;
            if (robot.station != from) return true;
            phase = RobotState::Idle;
            if (robot.order) phase = robot.view.carrying ? RobotState::ToDelivery : RobotState::ToPickup;
            battery = robot.view.battery;
        }
        if (recover(id, phase)) continue;
        int owner = -1;
        bool moved = false;
        for (const auto delta : directions) {
            const Cell next{from.x + delta.x, from.y + delta.y};
            if (!walkable(config.grid, next) || battery <= chargeDistance(next)) continue;
            const Tile tile = config.grid.cells[index(next)];
            if (tile == Tile::Charge || tile == Tile::Delivery) continue;
            if (move(id, from, {next}, phase)) { moved = true; break; }
            std::lock_guard lock(state);
            if (owner < 0) owner = cellOwner(next, id);
        }
        if (moved) return delay(id, std::chrono::milliseconds(config.stepMs));
        block(id, owner, phase);
        if (!waitForResource(id, std::chrono::milliseconds(5 + id))) break;
    }
    return false;
}

} // namespace warehouse
