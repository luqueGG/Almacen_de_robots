// Contrato compartido entre fase 1 (simulacion/presentacion) y fase 2 (motor
// concurrente). Tipos por valor, sin punteros a estado compartido y sin Raylib.
// No cambiar nombres ni campos sin documentarlo en docs/handoff.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace warehouse {

// Coordenadas enteras: origen superior izquierdo, x horizontal, y vertical.
struct Cell { int x{}, y{}; bool operator==(const Cell&) const = default; };

enum class Tile { Floor, Shelf, Pickup, Charge, Delivery, Wall };
enum class RobotState { Idle, ToPickup, ToDelivery, ToCharge, Charging, Waiting, Stopped };
enum class SyncMode { Mutex, Spinlock };

// cells en orden fila-major: indice = y * width + x.
struct Grid { int width{}, height{}; std::vector<Tile> cells; };

// stock cuenta unidades aun no recogidas.
struct Product { std::string sku; Cell pickup; int stock{}; };

// id > 0; 0 significa "sin pedido". Un pedido lleva una unidad de sku.
struct Order { std::uint64_t id{}; std::string sku; };

struct RobotView { int id{}; Cell position; RobotState state{RobotState::Idle}; int battery{100}; std::uint64_t orderId{}; bool carrying{}; std::vector<Cell> route; };

struct Metrics { std::uint64_t submitted{}, completed{}, rejected{}, pending{}, inFlight{}, moves{}, blockedMoves{}, deadlocks{}, waitNs{}, lockWaitNs{}, elapsedMs{}; };

struct Snapshot { Grid grid; std::vector<Product> inventory; std::vector<RobotView> robots; Metrics metrics; bool running{}, paused{}; SyncMode mode{SyncMode::Mutex}; };

struct Config { Grid grid; std::array<Cell,4> starts; std::vector<Product> inventory; std::vector<Order> orders; int stepMs{150}; int chargeMs{1000}; SyncMode mode{SyncMode::Mutex}; };

} // namespace warehouse
