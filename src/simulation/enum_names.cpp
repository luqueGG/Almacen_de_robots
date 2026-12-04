#include "warehouse/enum_names.hpp"

#include <array>
#include <utility>

namespace warehouse {
namespace {

constexpr std::array<std::pair<Tile, std::string_view>, 6> kTiles{{
    {Tile::Floor, "Floor"},
    {Tile::Shelf, "Shelf"},
    {Tile::Pickup, "Pickup"},
    {Tile::Charge, "Charge"},
    {Tile::Delivery, "Delivery"},
    {Tile::Wall, "Wall"},
}};

} // namespace

std::string_view tileName(Tile t) {
    for (const auto& [tile, name] : kTiles) {
        if (tile == t) return name;
    }
    return "Unknown";
}

std::optional<Tile> tileFromName(std::string_view name) {
    for (const auto& [tile, n] : kTiles) {
        if (n == name) return tile;
    }
    return std::nullopt;
}

std::string_view robotStateName(RobotState s) {
    switch (s) {
    case RobotState::Idle: return "Idle";
    case RobotState::ToPickup: return "ToPickup";
    case RobotState::ToDelivery: return "ToDelivery";
    case RobotState::ToCharge: return "ToCharge";
    case RobotState::Charging: return "Charging";
    case RobotState::Waiting: return "Waiting";
    case RobotState::Stopped: return "Stopped";
    }
    return "Unknown";
}

std::string_view syncModeName(SyncMode m) {
    return m == SyncMode::Spinlock ? "spinlock" : "mutex";
}

std::optional<SyncMode> syncModeFromName(std::string_view name) {
    if (name == "mutex") return SyncMode::Mutex;
    if (name == "spinlock") return SyncMode::Spinlock;
    return std::nullopt;
}

} // namespace warehouse
