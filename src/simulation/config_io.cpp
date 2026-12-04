#include "warehouse/config_io.hpp"

#include <cstddef>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "warehouse/enum_names.hpp"
#include "warehouse/geometry.hpp"

namespace warehouse {
namespace {

using nlohmann::json;

std::string cellText(Cell c) {
    std::ostringstream os;
    os << '(' << c.x << ',' << c.y << ')';
    return os.str();
}

Tile tileAt(const Grid& g, Cell c) {
    return g.cells[static_cast<std::size_t>(c.y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(c.x)];
}

// Devuelve una copia (evita referencias colgantes con argumentos temporales).
json field(const json& obj, const char* key, const std::string& where) {
    if (!obj.is_object() || !obj.contains(key)) {
        throw ConfigError("falta el campo '" + std::string(key) + "' en " + where);
    }
    return obj.at(key);
}

int intField(const json& obj, const char* key, const std::string& where) {
    const json v = field(obj, key, where);
    if (!v.is_number_integer()) throw ConfigError("'" + std::string(key) + "' en " + where + " debe ser entero");
    if (v.is_number_unsigned() && v.get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        throw ConfigError("'" + std::string(key) + "' en " + where + " fuera de rango");
    }
    const auto n = v.get<long long>();
    if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max()) {
        throw ConfigError("'" + std::string(key) + "' en " + where + " fuera de rango");
    }
    return static_cast<int>(n);
}

std::string stringField(const json& obj, const char* key, const std::string& where) {
    const json v = field(obj, key, where);
    if (!v.is_string()) throw ConfigError("'" + std::string(key) + "' en " + where + " debe ser texto");
    return v.get<std::string>();
}

Cell cellField(const json& v, const std::string& where) {
    return Cell{intField(v, "x", where), intField(v, "y", where)};
}

} // namespace

std::vector<std::string> validateConfig(const Config& c) {
    std::vector<std::string> errors;
    const Grid& g = c.grid;

    if (g.width <= 0 || g.height <= 0) {
        errors.push_back("width y height deben ser positivos");
        return errors;
    }
    if (!validGrid(g)) {
        errors.push_back("cells debe tener width*height = " + std::to_string(static_cast<std::uint64_t>(g.width) * static_cast<std::uint64_t>(g.height)) +
                         " elementos (tiene " + std::to_string(g.cells.size()) + ")");
        return errors;
    }

    // Starts: dentro de limites, transitables y distintos.
    for (std::size_t i = 0; i < c.starts.size(); ++i) {
        const Cell s = c.starts[i];
        const std::string who = "starts[" + std::to_string(i) + "] " + cellText(s);
        if (!inBounds(g, s)) errors.push_back(who + " fuera de limites");
        else if (!walkable(g, s)) errors.push_back(who + " no es transitable");
        for (std::size_t j = 0; j < i; ++j) {
            if (c.starts[j] == s) errors.push_back(who + " repetido con starts[" + std::to_string(j) + "]");
        }
    }

    // Estaciones minimas.
    int charges = 0, deliveries = 0, pickups = 0;
    std::vector<Cell> stations;
    for (int y = 0; y < g.height; ++y) {
        for (int x = 0; x < g.width; ++x) {
            const Tile t = tileAt(g, {x, y});
            if (tileName(t) == "Unknown") errors.push_back("Tile desconocido en " + cellText({x, y}));
            if (t == Tile::Charge) ++charges;
            if (t == Tile::Delivery) ++deliveries;
            if (t == Tile::Pickup) ++pickups;
            if (t == Tile::Charge || t == Tile::Delivery || t == Tile::Pickup) stations.push_back({x, y});
        }
    }
    if (charges < 2) errors.push_back("se requieren al menos 2 celdas Charge (hay " + std::to_string(charges) + ")");
    if (deliveries < 2) errors.push_back("se requieren al menos 2 celdas Delivery (hay " + std::to_string(deliveries) + ")");
    if (pickups < 2) errors.push_back("se requieren al menos 2 celdas Pickup (hay " + std::to_string(pickups) + ")");

    // Inventario.
    std::set<std::string> skus;
    for (std::size_t i = 0; i < c.inventory.size(); ++i) {
        const Product& p = c.inventory[i];
        const std::string who = "inventory[" + std::to_string(i) + "]";
        if (p.sku.empty()) errors.push_back(who + ": sku vacio");
        else if (!skus.insert(p.sku).second) errors.push_back(who + ": sku '" + p.sku + "' duplicado");
        if (!inBounds(g, p.pickup)) errors.push_back(who + ": pickup " + cellText(p.pickup) + " fuera de limites");
        else if (tileAt(g, p.pickup) != Tile::Pickup) errors.push_back(who + ": pickup " + cellText(p.pickup) + " no es una celda Pickup");
        if (p.stock < 0) errors.push_back(who + ": stock negativo");
    }

    // Pedidos.
    std::set<std::uint64_t> ids;
    for (std::size_t i = 0; i < c.orders.size(); ++i) {
        const Order& o = c.orders[i];
        const std::string who = "orders[" + std::to_string(i) + "]";
        if (o.id == 0) errors.push_back(who + ": id debe ser positivo");
        else if (!ids.insert(o.id).second) errors.push_back(who + ": id " + std::to_string(o.id) + " duplicado");
        if (!skus.count(o.sku)) errors.push_back(who + ": sku '" + o.sku + "' desconocido");
    }

    if (c.mode != SyncMode::Mutex && c.mode != SyncMode::Spinlock) errors.push_back("mode invalido");
    if (c.stepMs <= 0) errors.push_back("stepMs debe ser positivo");
    if (c.chargeMs < 0) errors.push_back("chargeMs no puede ser negativo");

    // Conectividad: todos los starts y estaciones alcanzables desde starts[0].
    if (errors.empty()) {
        const Cell origin = c.starts[0];
        for (std::size_t i = 1; i < c.starts.size(); ++i) {
            if (!findPath(g, origin, c.starts[i])) {
                errors.push_back("starts[" + std::to_string(i) + "] no esta conectado con starts[0]");
            }
        }
        for (const Cell s : stations) {
            if (!findPath(g, origin, s)) {
                errors.push_back(std::string(tileName(tileAt(g, s))) + " " + cellText(s) + " no es alcanzable desde starts[0]");
            }
        }
    }
    return errors;
}

Config parseConfigJson(std::string_view text) {
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        throw ConfigError(std::string("JSON invalido: ") + e.what());
    }
    if (!doc.is_object()) throw ConfigError("la raiz del JSON debe ser un objeto");

    Config c;
    c.grid.width = intField(doc, "width", "la raiz");
    c.grid.height = intField(doc, "height", "la raiz");

    const json cells = field(doc, "cells", "la raiz");
    if (!cells.is_array()) throw ConfigError("'cells' debe ser un arreglo plano de nombres de Tile");
    c.grid.cells.reserve(cells.size());
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (!cells[i].is_string()) throw ConfigError("cells[" + std::to_string(i) + "] debe ser texto");
        const auto t = tileFromName(cells[i].get<std::string>());
        if (!t) {
            throw ConfigError("cells[" + std::to_string(i) + "]: Tile desconocido '" + cells[i].get<std::string>() +
                              "' (validos: Floor, Shelf, Pickup, Charge, Delivery, Wall)");
        }
        c.grid.cells.push_back(*t);
    }

    const json starts = field(doc, "starts", "la raiz");
    if (!starts.is_array() || starts.size() != c.starts.size()) {
        throw ConfigError("'starts' debe ser un arreglo de exactamente 4 objetos {x, y}");
    }
    for (std::size_t i = 0; i < c.starts.size(); ++i) {
        c.starts[i] = cellField(starts[i], "starts[" + std::to_string(i) + "]");
    }

    const json inv = field(doc, "inventory", "la raiz");
    if (!inv.is_array()) throw ConfigError("'inventory' debe ser un arreglo");
    for (std::size_t i = 0; i < inv.size(); ++i) {
        const std::string where = "inventory[" + std::to_string(i) + "]";
        Product p;
        p.sku = stringField(inv[i], "sku", where);
        p.pickup = cellField(field(inv[i], "pickup", where), where + ".pickup");
        p.stock = intField(inv[i], "stock", where);
        c.inventory.push_back(std::move(p));
    }

    const json orders = field(doc, "orders", "la raiz");
    if (!orders.is_array()) throw ConfigError("'orders' debe ser un arreglo");
    for (std::size_t i = 0; i < orders.size(); ++i) {
        const std::string where = "orders[" + std::to_string(i) + "]";
        const json id = field(orders[i], "id", where);
        if (!id.is_number_integer() ||
            (id.is_number_unsigned() ? id.get<std::uint64_t>() == 0 : id.get<std::int64_t>() <= 0)) {
            throw ConfigError(where + ": id debe ser un entero positivo");
        }
        c.orders.push_back(Order{id.get<std::uint64_t>(), stringField(orders[i], "sku", where)});
    }

    c.stepMs = intField(doc, "stepMs", "la raiz");
    c.chargeMs = intField(doc, "chargeMs", "la raiz");
    const std::string mode = stringField(doc, "mode", "la raiz");
    const auto m = syncModeFromName(mode);
    if (!m) throw ConfigError("mode '" + mode + "' invalido (use \"mutex\" o \"spinlock\")");
    c.mode = *m;

    const auto errors = validateConfig(c);
    if (!errors.empty()) {
        std::string msg = "configuracion invalida:";
        for (const auto& e : errors) msg += "\n  - " + e;
        throw ConfigError(msg);
    }
    return c;
}

Config readConfigFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw ConfigError("no se pudo abrir el archivo de configuracion '" + file.string() + "'");
    std::ostringstream buf;
    buf << in.rdbuf();
    try {
        return parseConfigJson(buf.str());
    } catch (const ConfigError& e) {
        throw ConfigError(file.string() + ": " + e.what());
    }
}

} // namespace warehouse
