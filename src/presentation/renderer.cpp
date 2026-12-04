#include "renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

#include <raylib.h>

#include "warehouse/geometry.hpp"

namespace warehouse::presentation {
namespace {

using ui::kCell;

constexpr Color kInk{40, 44, 52, 255};
constexpr Color kMuted{110, 116, 128, 255};
constexpr Color kFloor{236, 236, 230, 255};
constexpr Color kGridLine{208, 208, 200, 255};
constexpr Color kWall{62, 66, 76, 255};
constexpr Color kShelf{156, 104, 58, 255};
constexpr Color kShelfDark{96, 60, 28, 255};
constexpr Color kPickupFill{255, 242, 190, 255};
constexpr Color kPickupInk{170, 115, 0, 255};
constexpr Color kChargeFill{212, 230, 255, 255};
constexpr Color kChargeInk{30, 90, 200, 255};
constexpr Color kDeliveryFill{212, 244, 216, 255};
constexpr Color kDeliveryInk{20, 130, 50, 255};
constexpr Color kBox{210, 164, 104, 255};
constexpr Color kBoxDark{120, 80, 38, 255};
constexpr Color kPanelBg{248, 248, 246, 255};

// Colores de los cuatro robots (coinciden con los sprites originales).
constexpr std::array<Color, 4> kRobotColors{{
    {40, 90, 220, 255},    // R1 azul
    {36, 150, 64, 255},    // R2 verde
    {205, 48, 48, 255},    // R3 rojo
    {146, 70, 200, 255},   // R4 violeta
}};
constexpr std::array<const char*, 4> kRobotColorNames{{"azul", "verde", "rojo", "violeta"}};

float f(int v) { return static_cast<float>(v); }

Color robotColor(int id) { return kRobotColors[static_cast<std::size_t>(std::clamp(id, 0, 3))]; }

Tile tileAt(const Grid& g, Cell c) {
    return g.cells[static_cast<std::size_t>(c.y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(c.x)];
}

void text(std::string_view s, int x, int y, int size, Color c) {
    const std::string tmp(s);
    DrawText(tmp.c_str(), x, y, size, c);
}

int textWidth(std::string_view s, int size) {
    const std::string tmp(s);
    return MeasureText(tmp.c_str(), size);
}

void drawSprite(const SpriteAtlas& atlas, SpriteId id, int frame, int x, int y) {
    DrawTextureRec(atlas.texture(id), SpriteAtlas::frameRect(frame, spriteSpec(id).frameSize), Vector2{f(x), f(y)}, WHITE);
}

// Rayo (simbolo de recarga) dentro de un cuadro de 32x32 en (x, y).
void drawBolt(int x, int y, float scale, Color c) {
    const Vector2 p0{f(x) + 18 * scale, f(y) + 4 * scale};
    const Vector2 p1{f(x) + 11 * scale, f(y) + 17 * scale};
    const Vector2 p2{f(x) + 17 * scale, f(y) + 17 * scale};
    const Vector2 p3{f(x) + 13 * scale, f(y) + 28 * scale};
    DrawLineEx(p0, p1, 2.5f * scale, c);
    DrawLineEx(p1, p2, 2.5f * scale, c);
    DrawLineEx(p2, p3, 2.5f * scale, c);
}

void drawCheck(int x, int y, Color c) {
    DrawLineEx(Vector2{f(x) + 9, f(y) + 17}, Vector2{f(x) + 14, f(y) + 23}, 3.0f, c);
    DrawLineEx(Vector2{f(x) + 14, f(y) + 23}, Vector2{f(x) + 24, f(y) + 10}, 3.0f, c);
}

void drawShelf(int x, int y) {
    DrawRectangle(x + 2, y + 2, kCell - 4, kCell - 4, kShelf);
    DrawRectangleLines(x + 2, y + 2, kCell - 4, kCell - 4, kShelfDark);
    DrawLine(x + 3, y + 12, x + kCell - 3, y + 12, kShelfDark);
    DrawLine(x + 3, y + 22, x + kCell - 3, y + 22, kShelfDark);
}

void drawTile(const Snapshot& s, const SpriteAtlas& atlas, Cell c) {
    const ui::Rect r = ui::cellRect(c);
    switch (tileAt(s.grid, c)) {
    case Tile::Floor:
        DrawRectangle(r.x, r.y, r.w, r.h, kFloor);
        break;
    case Tile::Wall:
        DrawRectangle(r.x, r.y, r.w, r.h, kWall);
        DrawRectangleLines(r.x + 1, r.y + 1, r.w - 2, r.h - 2, Color{80, 85, 96, 255});
        break;
    case Tile::Shelf:
        DrawRectangle(r.x, r.y, r.w, r.h, kFloor);
        drawShelf(r.x, r.y);
        break;
    case Tile::Pickup:
        DrawRectangle(r.x, r.y, r.w, r.h, kPickupFill);
        DrawRectangleLinesEx(Rectangle{f(r.x) + 1, f(r.y) + 1, f(r.w) - 2, f(r.h) - 2}, 2.0f, kPickupInk);
        text("P", r.x + 4, r.y + 3, 10, kPickupInk);
        // Flecha "recoger" hacia el estante.
        DrawTriangle(Vector2{f(r.x) + 16, f(r.y) + 6}, Vector2{f(r.x) + 11, f(r.y) + 13},
                     Vector2{f(r.x) + 21, f(r.y) + 13}, kPickupInk);
        break;
    case Tile::Charge:
        DrawRectangle(r.x, r.y, r.w, r.h, kChargeFill);
        if (atlas.has(SpriteId::GoalBlue)) drawSprite(atlas, SpriteId::GoalBlue, 0, r.x, r.y);
        drawBolt(r.x, r.y, 1.0f, Color{250, 200, 20, 255});
        text("C", r.x + 3, r.y + 2, 10, kChargeInk);
        DrawRectangleLinesEx(Rectangle{f(r.x) + 1, f(r.y) + 1, f(r.w) - 2, f(r.h) - 2}, 2.0f, kChargeInk);
        break;
    case Tile::Delivery:
        DrawRectangle(r.x, r.y, r.w, r.h, kDeliveryFill);
        if (atlas.has(SpriteId::GoalGreen)) drawSprite(atlas, SpriteId::GoalGreen, 0, r.x, r.y);
        drawCheck(r.x, r.y, kDeliveryInk);
        text("D", r.x + 3, r.y + 2, 10, kDeliveryInk);
        DrawRectangleLinesEx(Rectangle{f(r.x) + 1, f(r.y) + 1, f(r.w) - 2, f(r.h) - 2}, 2.0f, kDeliveryInk);
        break;
    }
}

void drawBox(int x, int y, int w, int h, bool empty) {
    const Color fill = empty ? Color{220, 214, 204, 255} : kBox;
    DrawRectangle(x, y, w, h, fill);
    DrawRectangleLines(x, y, w, h, kBoxDark);
    DrawLine(x + w / 2, y, x + w / 2, y + h / 2, kBoxDark);   // cinta
}

// Mercancia: caja en el estante adyacente al pickup, con la cantidad.
void drawGoods(const Snapshot& s) {
    static constexpr std::array<Cell, 4> dirs{{{0, -1}, {-1, 0}, {1, 0}, {0, 1}}};
    for (const Product& p : s.inventory) {
        if (!inBounds(s.grid, p.pickup)) continue;
        Cell shelf = p.pickup;
        bool found = false;
        for (const Cell d : dirs) {
            const Cell n{p.pickup.x + d.x, p.pickup.y + d.y};
            if (inBounds(s.grid, n) && tileAt(s.grid, n) == Tile::Shelf) { shelf = n; found = true; break; }
        }
        const ui::Rect r = ui::cellRect(shelf);
        const bool empty = p.stock <= 0;
        if (found) {
            drawBox(r.x + 5, r.y + 4, 22, 14, empty);
            const std::string qty = "x" + std::to_string(p.stock);
            const int tw = textWidth(qty, 10);
            DrawRectangle(r.x + 16 - tw / 2 - 2, r.y + 19, tw + 4, 11, Color{255, 255, 255, 230});
            text(qty, r.x + 16 - tw / 2, r.y + 20, 10, empty ? Color{200, 30, 30, 255} : kInk);
        } else {
            // Pickup sin estante adyacente: caja y cantidad en la propia celda.
            drawBox(r.x + 20, r.y + 3, 10, 8, empty);
            text("x" + std::to_string(p.stock), r.x + 20, r.y + 12, 10, empty ? Color{200, 30, 30, 255} : kInk);
        }
        // SKU abreviado en el pickup.
        const std::string abbr = p.sku.substr(0, 3);
        const ui::Rect pr = ui::cellRect(p.pickup);
        text(abbr, pr.x + 16 - textWidth(abbr, 10) / 2, pr.y + 20, 10, kPickupInk);
    }
}

void drawGridLines(const Grid& g) {
    const int x0 = ui::kGridX, y0 = ui::kGridY;
    const int w = g.width * kCell, h = g.height * kCell;
    for (int x = 0; x <= g.width; ++x) DrawLine(x0 + x * kCell, y0, x0 + x * kCell, y0 + h, kGridLine);
    for (int y = 0; y <= g.height; ++y) DrawLine(x0, y0 + y * kCell, x0 + w, y0 + y * kCell, kGridLine);
    DrawRectangleLines(x0 - 1, y0 - 1, w + 2, h + 2, kInk);
}

Vector2 cellCenter(Cell c) {
    const ui::Rect r = ui::cellRect(c);
    return Vector2{f(r.x) + f(kCell) / 2.0f, f(r.y) + f(kCell) / 2.0f};
}

void drawRoutes(const Snapshot& s) {
    for (const RobotView& r : s.robots) {
        if (r.route.empty()) continue;
        const Color c = Fade(robotColor(r.id), 0.55f);
        Vector2 prev = cellCenter(r.position);
        for (const Cell& step : r.route) {
            const Vector2 cur = cellCenter(step);
            DrawLineEx(prev, cur, 3.0f, c);
            prev = cur;
        }
        DrawCircleV(prev, 5.0f, c);
        DrawCircleLinesV(prev, 7.0f, robotColor(r.id));
    }
}

Color batteryColor(int b) {
    if (b > 50) return Color{40, 170, 70, 255};
    if (b > 20) return Color{235, 170, 20, 255};
    return Color{215, 40, 40, 255};
}

void drawRobot(const SpriteAtlas& atlas, const RobotView& r) {
    const ui::Rect rc = ui::cellRect(r.position);
    const Color col = robotColor(r.id);
    // Celda ocupada: borde del color del robot.
    DrawRectangleLinesEx(Rectangle{f(rc.x), f(rc.y), f(kCell), f(kCell)}, 2.0f, col);
    const SpriteId sid = robotSprite(r.id);
    if (atlas.has(sid)) {
        drawSprite(atlas, sid, kRobotFrame, rc.x, rc.y);
    } else {
        // Primitiva SOLO de diagnostico (falta el BMP real).
        DrawCircle(rc.x + 16, rc.y + 16, 12.0f, col);
        text("?", rc.x + 13, rc.y + 9, 16, WHITE);
    }
    // Etiqueta R1..R4.
    const std::string tag = "R" + std::to_string(r.id + 1);
    DrawRectangle(rc.x, rc.y, textWidth(tag, 10) + 4, 11, col);
    text(tag, rc.x + 2, rc.y + 1, 10, WHITE);
    // Bateria.
    DrawRectangle(rc.x + 3, rc.y + kCell - 4, kCell - 6, 3, Color{40, 40, 40, 200});
    DrawRectangle(rc.x + 3, rc.y + kCell - 4, (kCell - 6) * std::clamp(r.battery, 0, 100) / 100, 3, batteryColor(r.battery));
    // Indicadores de estado.
    if (r.state == RobotState::Waiting) {
        DrawCircle(rc.x + kCell - 6, rc.y + 6, 6.0f, Color{250, 200, 20, 255});
        text("!", rc.x + kCell - 8, rc.y + 1, 10, kInk);
    } else if (r.state == RobotState::Charging) {
        DrawCircle(rc.x + kCell - 6, rc.y + 6, 6.0f, kChargeInk);
        drawBolt(rc.x + kCell - 12, rc.y, 0.38f, Color{250, 220, 40, 255});
    }
    if (r.carrying) drawBox(rc.x + kCell - 11, rc.y + 16, 9, 7, false);
}

void drawHeader(const FrameView& v) {
    text("ALMACEN DE ROBOTS", ui::kGridX, 16, 24, kInk);
    text("Sistemas Operativos - 4 robots, pedidos, inventario y estaciones", ui::kGridX, 44, 12, kMuted);
    if (v.sourceLabel == "PREVIEW") {
        const char* note = "PREVIEW  demostracion secuencial, sin concurrencia ni metricas reales";
        const int w = MeasureText(note, 12) + 16;
        DrawRectangle(ui::kGridX, 60, w, 18, Color{230, 110, 20, 255});
        DrawText(note, ui::kGridX + 8, 63, 12, WHITE);
    } else {
        text(v.sourceLabel, ui::kGridX, 62, 12, kMuted);
    }
    // Estado del ciclo de vida.
    const std::string_view lc = ui::lifecycleLabel(v.lifecycle);
    Color lcColor = kMuted;
    if (v.lifecycle == Lifecycle::Running) lcColor = Color{36, 150, 64, 255};
    if (v.lifecycle == Lifecycle::Paused) lcColor = Color{220, 150, 0, 255};
    if (v.lifecycle == Lifecycle::Stopped) lcColor = Color{205, 48, 48, 255};
    const int lw = textWidth(lc, 16) + 20;
    DrawRectangle(ui::kPanelX, 18, lw, 26, lcColor);
    text(lc, ui::kPanelX + 10, 23, 16, WHITE);
    text("FPS " + std::to_string(GetFPS()), ui::kPanelX + lw + 12, 24, 14, kMuted);
}

void drawButtons(const FrameView& v) {
    text("Controles", ui::kPanelX, 88, 16, kInk);
    for (const ui::Button& b : v.buttons) {
        const auto& r = b.rect;
        Color bg = b.enabled ? Color{252, 252, 252, 255} : Color{226, 226, 224, 255};
        Color fg = b.enabled ? kInk : Color{160, 160, 160, 255};
        if (b.active) { bg = kChargeInk; fg = WHITE; }
        if (b.enabled && v.hoveredButton && *v.hoveredButton == b.id && !b.active) bg = Color{232, 240, 255, 255};
        DrawRectangle(r.x, r.y, r.w, r.h, bg);
        DrawRectangleLines(r.x, r.y, r.w, r.h, b.enabled ? kMuted : Color{200, 200, 200, 255});
        const int tw = textWidth(b.label, 16);
        text(b.label, r.x + (r.w - tw) / 2, r.y + 8, 16, fg);
        text(b.shortcut, r.x + r.w - textWidth(b.shortcut, 10) - 3, r.y + 2, 10, b.active ? WHITE : Color{150, 150, 150, 255});
    }
    // Rotulo del selector de modo (3a fila, columnas 2-3).
    const int lx = ui::kPanelX + 2 * (128 + 10) + 4;
    text("Modo de sincronizacion", lx, 190, 12, kInk);
    text(v.lifecycle == Lifecycle::Ready ? "elegir antes de iniciar" : "fijo durante la ejecucion", lx, 205, 10, kMuted);
}

void drawMetrics(const FrameView& v) {
    const int y0 = 232;
    text("Metricas del snapshot", ui::kPanelX, y0, 16, kInk);
    const auto rows = ui::metricRows(v.snapshot, v.capabilities);
    const int colW = ui::kPanelW / 2;
    const std::size_t perCol = (rows.size() + 1) / 2;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const int col = static_cast<int>(i / perCol);
        const int row = static_cast<int>(i % perCol);
        const int x = ui::kPanelX + col * colW;
        const int y = y0 + 22 + row * 18;
        const auto& pr = rows[i];
        text(pr.label, x, y, 12, kMuted);
        Color vc = pr.available ? kInk : Color{170, 170, 170, 255};
        if (pr.value == "INCONSISTENTE") vc = Color{205, 48, 48, 255};
        text(pr.value, x + colW - 12 - textWidth(pr.value, 12), y, 12, vc);
    }
}

void drawRobotsPanel(const FrameView& v) {
    const int y0 = 400;
    text("Robots", ui::kPanelX, y0, 16, kInk);
    for (const RobotView& r : v.snapshot.robots) {
        const int y = y0 + 22 + r.id * 36;
        const int x = ui::kPanelX;
        DrawRectangle(x, y, ui::kPanelW, 34, r.id % 2 == 0 ? Color{240, 240, 236, 255} : kPanelBg);
        DrawRectangle(x, y, 4, 34, robotColor(r.id));
        const SpriteId sid = robotSprite(r.id);
        if (v.atlas.has(sid)) drawSprite(v.atlas, sid, kRobotFrame, x + 8, y + 1);
        else DrawCircle(x + 24, y + 17, 12.0f, robotColor(r.id));
        const std::string name = "R" + std::to_string(r.id + 1) + " " + kRobotColorNames[static_cast<std::size_t>(std::clamp(r.id, 0, 3))];
        text(name, x + 46, y + 3, 14, robotColor(r.id));
        text(ui::stateLabel(r.state), x + 46, y + 19, 12, kInk);
        // Bateria.
        const int bx = x + 160;
        text("Bat", bx, y + 4, 10, kMuted);
        DrawRectangle(bx, y + 16, 90, 10, Color{220, 220, 220, 255});
        DrawRectangle(bx, y + 16, 90 * std::clamp(r.battery, 0, 100) / 100, 10, batteryColor(r.battery));
        DrawRectangleLines(bx, y + 16, 90, 10, kMuted);
        text(std::to_string(r.battery) + "%", bx + 96, y + 15, 12, kInk);
        // Pedido y carga.
        const int ox = x + 300;
        text(r.orderId != 0 ? "Pedido #" + std::to_string(r.orderId) : std::string("Sin pedido"), ox, y + 3, 12, kInk);
        text(r.carrying ? "lleva 1 unidad" : "sin carga", ox, y + 19, 10, kMuted);
        const std::string pos = "(" + std::to_string(r.position.x) + "," + std::to_string(r.position.y) + ")";
        text(pos, x + ui::kPanelW - textWidth(pos, 12) - 6, y + 3, 12, kMuted);
        const std::string route = "ruta " + std::to_string(r.route.size());
        text(route, x + ui::kPanelW - textWidth(route, 10) - 6, y + 20, 10, kMuted);
    }
}

void drawInventory(const FrameView& v) {
    const int y0 = 572;
    text("Inventario (unidades sin recoger)", ui::kPanelX, y0, 16, kInk);
    const int colW = ui::kPanelW / 3;
    for (std::size_t i = 0; i < v.snapshot.inventory.size(); ++i) {
        const Product& p = v.snapshot.inventory[i];
        const int x = ui::kPanelX + static_cast<int>(i % 3) * colW;
        const int y = y0 + 22 + static_cast<int>(i / 3) * 20;
        drawBox(x, y + 1, 14, 11, p.stock <= 0);
        text(p.sku, x + 20, y, 12, kInk);
        const std::string qty = std::to_string(p.stock) + " u";
        text(qty, x + colW - 16 - textWidth(qty, 12), y, 12, p.stock <= 0 ? Color{205, 48, 48, 255} : kInk);
    }
}

void drawLegend(const FrameView& v) {
    const int y = ui::kGridY + v.snapshot.grid.height * kCell + 10;
    int x = ui::kGridX;
    auto swatch = [&](Tile t, const char* label) {
        DrawRectangle(x, y, kCell, kCell, kFloor);
        switch (t) {
        case Tile::Shelf: drawShelf(x, y); break;
        case Tile::Pickup:
            DrawRectangle(x, y, kCell, kCell, kPickupFill);
            DrawRectangleLinesEx(Rectangle{f(x) + 1, f(y) + 1, f(kCell) - 2, f(kCell) - 2}, 2.0f, kPickupInk);
            text("P", x + 4, y + 3, 10, kPickupInk);
            break;
        case Tile::Charge:
            DrawRectangle(x, y, kCell, kCell, kChargeFill);
            drawBolt(x, y, 1.0f, Color{250, 200, 20, 255});
            DrawRectangleLinesEx(Rectangle{f(x) + 1, f(y) + 1, f(kCell) - 2, f(kCell) - 2}, 2.0f, kChargeInk);
            break;
        case Tile::Delivery:
            DrawRectangle(x, y, kCell, kCell, kDeliveryFill);
            drawCheck(x, y, kDeliveryInk);
            DrawRectangleLinesEx(Rectangle{f(x) + 1, f(y) + 1, f(kCell) - 2, f(kCell) - 2}, 2.0f, kDeliveryInk);
            break;
        case Tile::Wall: DrawRectangle(x, y, kCell, kCell, kWall); break;
        default: break;
        }
        text(label, x + kCell + 6, y + 10, 12, kInk);
        x += kCell + 12 + textWidth(label, 12) + 18;
    };
    swatch(Tile::Shelf, "Estante (no transitable)");
    swatch(Tile::Pickup, "Pickup");
    swatch(Tile::Charge, "Recarga");
    swatch(Tile::Delivery, "Entrega");
    swatch(Tile::Wall, "Muro");

    const int y2 = y + kCell + 10;
    drawBox(ui::kGridX, y2 + 2, 16, 12, false);
    text("xN = unidades en estante", ui::kGridX + 22, y2 + 3, 12, kInk);
    text("Linea: ruta planificada   Borde: celda ocupada   !: esperando   V: mostrar/ocultar rutas",
         ui::kGridX + 190, y2 + 3, 10, kMuted);
}

void drawStatus(const FrameView& v) {
    int y = ui::kWindowH - 22;
    if (!v.assetErrors.empty()) {
        text("ERROR de assets (se usa primitiva de diagnostico): " + v.assetErrors.front(), ui::kGridX, y, 10,
             Color{205, 48, 48, 255});
        y -= 14;
    }
    if (!v.status.empty()) text(v.status, ui::kPanelX, ui::kWindowH - 40, 12, kInk);
}

void drawHover(const FrameView& v) {
    if (!v.hoveredCell) return;
    const Cell c = *v.hoveredCell;
    const ui::Rect r = ui::cellRect(c);
    DrawRectangleLines(r.x, r.y, r.w, r.h, Color{0, 0, 0, 120});
    std::string info = "(" + std::to_string(c.x) + "," + std::to_string(c.y) + ") ";
    switch (tileAt(v.snapshot.grid, c)) {
    case Tile::Floor: info += "Pasillo"; break;
    case Tile::Shelf: info += "Estante"; break;
    case Tile::Pickup: info += "Pickup"; break;
    case Tile::Charge: info += "Recarga"; break;
    case Tile::Delivery: info += "Entrega"; break;
    case Tile::Wall: info += "Muro"; break;
    }
    for (const Product& p : v.snapshot.inventory) {
        if (p.pickup == c) info += "  " + p.sku + ": " + std::to_string(p.stock) + " u";
    }
    for (const RobotView& rb : v.snapshot.robots) {
        if (rb.position == c) info += "  R" + std::to_string(rb.id + 1);
    }
    const int tw = textWidth(info, 12) + 10;
    const int tx = std::min(r.x + kCell + 4, ui::kGridX + v.snapshot.grid.width * kCell - tw);
    DrawRectangle(tx, r.y - 18, tw, 16, Color{30, 30, 30, 220});
    text(info, tx + 5, r.y - 16, 12, WHITE);
}

} // namespace

void drawFrame(const FrameView& v) {
    ClearBackground(kPanelBg);
    const Snapshot& s = v.snapshot;
    if (validGrid(s.grid)) {
        for (int y = 0; y < s.grid.height; ++y)
            for (int x = 0; x < s.grid.width; ++x) drawTile(s, v.atlas, Cell{x, y});
        drawGoods(s);
        drawGridLines(s.grid);
        if (v.showRoutes) drawRoutes(s);
        for (const RobotView& r : s.robots) drawRobot(v.atlas, r);
        drawLegend(v);
        drawHover(v);
    } else {
        text("Snapshot sin cuadricula valida", ui::kGridX, ui::kGridY, 20, Color{205, 48, 48, 255});
    }
    drawHeader(v);
    drawButtons(v);
    drawMetrics(v);
    drawRobotsPanel(v);
    drawInventory(v);
    drawStatus(v);
}

} // namespace warehouse::presentation
