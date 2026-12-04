#include "engine_impl.hpp"

#include <algorithm>
#include <stdexcept>

#include "warehouse/geometry.hpp"

namespace warehouse {

bool Engine::Impl::charge(int id) {
    while (checkpoint(id)) {
        const auto position = reserveStation(id, Tile::Charge);
        if (!position) {
            if (!checkpoint(id)) return false;
            throw std::runtime_error("robot " + std::to_string(id) + " sin estacion de recarga alcanzable");
        }
        const auto result = travel(id, *position, 0, true);
        if (result == Travel::LostStation) continue;
        if (result == Travel::Interrupted) return false;
        if (result == Travel::Battery) {
            std::lock_guard lock(state);
            releaseStation(at(id));
            continue;
        }
        {
            std::shared_lock gate(snapshotGate);
            std::lock_guard lock(state);
            at(id).view.state = RobotState::Charging;
            event(id, "charge_begin");
        }
        if (!delay(id, std::chrono::milliseconds(config.chargeMs))) return false;
        {
            std::shared_lock gate(snapshotGate);
            std::lock_guard lock(state);
            at(id).view.battery = 100;
            event(id, "charge_end");
        }
        return leaveStation(id);
    }
    return false;
}

void Engine::Impl::finish(int id, bool delivered, std::string reason) {
    std::shared_lock gate(snapshotGate);
    std::lock_guard lock(state);
    auto& robot = at(id);
    event(id, delivered ? "delivered" : "rejected",
          delivered ? robot.order->sku : std::move(reason));
    (delivered ? completed : rejected).fetch_add(1, std::memory_order_relaxed);
    robot.view.orderId = 0;
    robot.view.carrying = false;
    robot.view.state = RobotState::Idle;
    robot.view.route.clear();
    robot.blocker = -1;
    robot.age = 0;
    robot.order.reset();
}

void Engine::Impl::fulfill(int id) {
    const auto& sku = at(id).order->sku;
    const auto product = std::find_if(config.inventory.begin(), config.inventory.end(),
                                       [&](const Product& item) { return item.sku == sku; });
    const auto pickup = product->pickup;
    const auto reserve = deliveryBudget(pickup);
    bool charged = false;
    while (checkpoint(id)) {
        const auto result = travel(id, pickup, reserve);
        if (result == Travel::Interrupted) return;
        if (result == Travel::Reached) break;
        if (reserve > 100 || charged) {
            finish(id, false, "ruta a recogida, entrega y recarga fuera de autonomia");
            return;
        }
        if (!charge(id)) return;
        charged = true;
    }
    if (!checkpoint(id)) return;
    bool picked;
    {
        std::shared_lock gate(snapshotGate);
        picked = inventory.take(static_cast<std::size_t>(product - config.inventory.begin()), lockWaitNs);
        if (picked) {
            std::lock_guard lock(state);
            auto& view = at(id).view;
            view.carrying = true;
            view.state = RobotState::ToDelivery;
            event(id, "picked", sku);
        }
    }
    if (!picked) {
        finish(id, false, "sin stock: " + sku);
        return;
    }
    charged = false;
    while (checkpoint(id)) {
        const auto position = reserveStation(id, Tile::Delivery);
        if (!position) {
            if (!checkpoint(id)) return;
            if (charged) throw std::runtime_error("ninguna entrega alcanzable tras recargar");
            if (!charge(id)) return;
            charged = true;
            continue;
        }
        const auto result = travel(id, *position, chargeDistance(*position) + 2, true);
        if (result == Travel::Interrupted) return;
        if (result == Travel::LostStation) continue;
        if (result == Travel::Battery) {
            {
                std::lock_guard lock(state);
                releaseStation(at(id));
            }
            if (charged) throw std::runtime_error("ruta de entrega agota la autonomia");
            if (!charge(id)) return;
            charged = true;
            continue;
        }
        finish(id, true);
        leaveStation(id);
        return;
    }
}

} // namespace warehouse
