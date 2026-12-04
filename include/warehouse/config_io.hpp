// Cargador y validador reutilizable de la configuracion (data/warehouse.json).
// Fase 1 lo usa en warehouse_preview; fase 2 puede implementar
// warehouse::loadConfig (engine.hpp) delegando en readConfigFile para que CLI,
// GUI y preview compartan exactamente las mismas reglas.
#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "warehouse/contracts.hpp"

namespace warehouse {

// Error de configuracion con mensaje legible (uno o varios problemas).
class ConfigError : public std::runtime_error {
public:
    explicit ConfigError(const std::string& msg) : std::runtime_error(msg) {}
};

// Reglas semanticas. Devuelve la lista de problemas; vacia = valida.
// Comprueba: tamano de la cuadricula, 4 starts distintos y transitables,
// >= 2 Charge, >= 2 Delivery, >= 2 Pickup, inventario (sku no vacio y unico,
// pickup sobre celda Pickup, stock >= 0), pedidos (id > 0 unico, sku
// conocido), stepMs > 0, chargeMs >= 0 y conectividad de starts y estaciones.
std::vector<std::string> validateConfig(const Config& config);

// Analiza el texto JSON y valida. Lanza ConfigError si hay errores.
Config parseConfigJson(std::string_view jsonText);

// Lee el archivo y llama a parseConfigJson. Lanza ConfigError (incluye ruta).
Config readConfigFile(const std::filesystem::path& file);

} // namespace warehouse
