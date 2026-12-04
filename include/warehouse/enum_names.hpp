// Conversion texto <-> enums del contrato. Usado por el cargador JSON, la GUI
// y la persistencia; nombres identicos a los de data/warehouse.json.
#pragma once

#include <optional>
#include <string_view>

#include "warehouse/contracts.hpp"

namespace warehouse {

std::string_view tileName(Tile);                 // "Floor", "Shelf", ...
std::optional<Tile> tileFromName(std::string_view);

std::string_view robotStateName(RobotState);     // "Idle", "ToPickup", ...

std::string_view syncModeName(SyncMode);         // "mutex" | "spinlock"
std::optional<SyncMode> syncModeFromName(std::string_view);

} // namespace warehouse
