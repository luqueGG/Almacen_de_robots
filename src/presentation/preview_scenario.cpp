#include "preview_scenario.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "warehouse/geometry.hpp"
#include "warehouse/robot_logic.hpp"

namespace warehouse::presentation {
namespace {

Tile tileAt(const Grid& g, Cell c) {
    return g.cells[static_cast<std::size_t>(c.y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(c.x)];
}

// Pasos bloqueados antes de recalcular la ruta evitando a los otros robots.
constexpr int kReplanAfter = 2;
// Sin pedidos pendientes, un robot con menos bateria que esto va a recargar.
constexpr int kIdleRechargeBelow = 50;

} // namespace

PreviewScenario::PreviewScenario(Config config) : config_(std::move(config)) {
    inventory_ = config_.inventory;
    queue_.assign(config_.orders.begin(), config_.orders.end());
    robots_.resize(config_.starts.size());
    for (std::size_t i = 0; i < robots_.size(); ++i) {
        robots_[i].view.id = static_cast<int>(i);
        robots_[i].view.position = config_.starts[i];
    }
}

void PreviewScenario::step() {
    ++steps_;
    // Orden fijo por ID: cada robot ve las posiciones ya actualizadas de los
    // anteriores, asi nunca hay dos robots en una celda ni intercambios.
    for (Robot& r : robots_) act(r);
}

void PreviewScenario::act(Robot& r) {
    if (r.view.state == RobotState::Charging) {
        const int total = std::max(1, config_.chargeMs / config_.stepMs);
        const int inc = (100 + total - 1) / total;
        r.view.battery = std::min(100, r.view.battery + inc);
        if (--r.chargeLeft <= 0) {
            r.view.battery = 100;
            r.phase = RobotState::Idle;
            r.view.state = RobotState::Idle;
        }
        return;
    }
    if (!r.view.route.empty()) {
        moveOrWait(r);
        return;
    }
    decide(r);
}

void PreviewScenario::decide(Robot& r) {
    const Cell pos = r.view.position;
    const auto charge = chooseTarget(config_.grid, pos, Tile::Charge);

    if (!queue_.empty()) {
        const Order order = queue_.front();
        Product* product = productFor(order.sku);
        if (product == nullptr || product->stock <= 0) {
            queue_.pop_front();
            ++rejected_;   // sin stock: se rechaza una sola vez
            return;
        }
        // Recarga preventiva: bateria para ir al pickup, entregar y llegar a
        // una estacion de carga, con margen.
        int need = -1;
        const auto delivery = chooseTarget(config_.grid, product->pickup, Tile::Delivery);
        if (delivery) {
            const auto chargeAfter = chooseTarget(config_.grid, *delivery, Tile::Charge);
            const int a = routeCost(pos, product->pickup);
            const int b = routeCost(product->pickup, *delivery);
            const int c = chargeAfter ? routeCost(*delivery, *chargeAfter) : -1;
            if (a >= 0 && b >= 0 && c >= 0) need = a + b + c + kBatteryMargin;
        }
        if (need >= 0 && r.view.battery < need && r.view.battery < 100 && charge) {
            planTo(r, *charge, RobotState::ToCharge);
            return;
        }
        queue_.pop_front();
        r.view.orderId = order.id;
        r.sku = order.sku;
        if (!planTo(r, product->pickup, RobotState::ToPickup)) {
            ++rejected_;   // inalcanzable (la validacion de config lo evita)
            r.view.orderId = 0;
            r.sku.clear();
        }
        return;
    }

    if (r.view.battery < kIdleRechargeBelow && charge) {
        planTo(r, *charge, RobotState::ToCharge);
        return;
    }
    // Sin trabajo: liberar estaciones volviendo a la celda inicial.
    if (tileAt(config_.grid, pos) != Tile::Floor) {
        planTo(r, config_.starts[static_cast<std::size_t>(r.view.id)], RobotState::Idle);
    }
}

void PreviewScenario::moveOrWait(Robot& r) {
    const Cell next = r.view.route.front();
    if (r.view.battery <= 0) {
        r.view.state = RobotState::Waiting;   // sin energia: no se mueve
        return;
    }
    if (occupied(next, r.view.id)) {
        ++blockedMoves_;
        ++r.waitSteps;
        r.view.state = RobotState::Waiting;
        if (r.waitSteps >= kReplanAfter) {
            const auto alt = findPath(config_.grid, r.view.position, r.goal, othersPositions(r.view.id));
            if (alt && !alt->empty()) r.view.route = *alt;
        }
        return;
    }
    r.view.position = next;
    r.view.route.erase(r.view.route.begin());
    r.view.battery = batteryAfterMove(r.view.battery);
    ++moves_;
    r.waitSteps = 0;
    r.view.state = r.phase;
    if (r.view.route.empty()) arrive(r);
}

void PreviewScenario::arrive(Robot& r) {
    switch (r.phase) {
    case RobotState::ToPickup: {
        Product* product = productFor(r.sku);
        if (product != nullptr && product->stock > 0) {
            --product->stock;   // nunca negativo
            r.view.carrying = true;
            const auto delivery = chooseTarget(config_.grid, r.view.position, Tile::Delivery);
            if (delivery && planTo(r, *delivery, RobotState::ToDelivery)) return;
            // Sin entrega posible: devolver la unidad exactamente una vez.
            ++product->stock;
            r.view.carrying = false;
        }
        ++rejected_;
        r.view.orderId = 0;
        r.sku.clear();
        r.phase = RobotState::Idle;
        r.view.state = RobotState::Idle;
        return;
    }
    case RobotState::ToDelivery:
        ++completed_;
        r.view.carrying = false;
        r.view.orderId = 0;
        r.sku.clear();
        r.phase = RobotState::Idle;
        r.view.state = RobotState::Idle;
        return;
    case RobotState::ToCharge:
        r.phase = RobotState::Charging;
        r.view.state = RobotState::Charging;
        r.chargeLeft = std::max(1, config_.chargeMs / config_.stepMs);
        return;
    default:
        r.phase = RobotState::Idle;
        r.view.state = RobotState::Idle;
        return;
    }
}

bool PreviewScenario::planTo(Robot& r, Cell goal, RobotState phase) {
    const auto route = findPath(config_.grid, r.view.position, goal);
    if (!route) return false;
    r.goal = goal;
    r.phase = phase;
    r.view.state = phase;
    r.view.route = *route;
    r.waitSteps = 0;
    if (r.view.route.empty()) arrive(r);
    return true;
}

bool PreviewScenario::occupied(Cell c, int exceptId) const {
    return std::any_of(robots_.begin(), robots_.end(), [&](const Robot& o) {
        return o.view.id != exceptId && o.view.position == c;
    });
}

std::vector<Cell> PreviewScenario::othersPositions(int exceptId) const {
    std::vector<Cell> out;
    for (const Robot& o : robots_) {
        if (o.view.id != exceptId) out.push_back(o.view.position);
    }
    return out;
}

Product* PreviewScenario::productFor(const std::string& sku) {
    for (Product& p : inventory_) {
        if (p.sku == sku) return &p;
    }
    return nullptr;
}

int PreviewScenario::routeCost(Cell from, Cell to) const {
    const auto route = findPath(config_.grid, from, to);
    return route ? static_cast<int>(route->size()) : -1;
}

Snapshot PreviewScenario::snapshot() const {
    Snapshot s;
    s.grid = config_.grid;
    s.inventory = inventory_;
    s.robots.reserve(robots_.size());
    std::uint64_t inFlight = 0;
    for (const Robot& r : robots_) {
        s.robots.push_back(r.view);
        if (r.view.orderId != 0) ++inFlight;
    }
    s.metrics.submitted = config_.orders.size();
    s.metrics.completed = completed_;
    s.metrics.rejected = rejected_;
    s.metrics.pending = queue_.size();
    s.metrics.inFlight = inFlight;
    s.metrics.moves = moves_;
    s.metrics.blockedMoves = blockedMoves_;
    // deadlocks, waitNs y lockWaitNs no se miden en la preview (quedan en 0 y
    // la GUI los muestra como N/D segun SourceCapabilities).
    s.metrics.elapsedMs = steps_ * static_cast<std::uint64_t>(config_.stepMs);   // tiempo SIMULADO
    s.mode = config_.mode;
    return s;
}

} // namespace warehouse::presentation
