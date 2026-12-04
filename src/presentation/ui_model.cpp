#include "ui_model.hpp"

#include <cstdio>

#include "warehouse/enum_names.hpp"
#include "warehouse/geometry.hpp"

namespace warehouse::presentation::ui {
namespace {

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

constexpr int kBtnW = 128;
constexpr int kBtnH = 30;
constexpr int kGap = 10;
constexpr int kControlsY = 108;

} // namespace

bool controlEnabled(Control c, Lifecycle l) {
    switch (c) {
    case Control::Start: return l == Lifecycle::Ready;
    case Control::Pause: return l == Lifecycle::Running;
    case Control::Resume: return l == Lifecycle::Paused;
    case Control::Stop: return l == Lifecycle::Running || l == Lifecycle::Paused;
    case Control::ModeMutex:
    case Control::ModeSpinlock: return l == Lifecycle::Ready;
    case Control::Reset:
    case Control::Save:
    case Control::Quit: return true;
    }
    return false;
}

std::vector<Button> layoutControls(Lifecycle l, SyncMode selected) {
    struct Spec { Control id; std::string_view label; std::string_view key; int col; int row; };
    static constexpr Spec specs[] = {
        {Control::Start, "Iniciar", "Espacio", 0, 0},
        {Control::Pause, "Pausar", "Espacio", 1, 0},
        {Control::Resume, "Reanudar", "Espacio", 2, 0},
        {Control::Stop, "Detener", "T", 3, 0},
        {Control::Reset, "Reiniciar", "R", 0, 1},
        {Control::Save, "Guardar", "G", 1, 1},
        {Control::Quit, "Salir", "Esc", 3, 1},
        {Control::ModeMutex, "Mutex", "M", 0, 2},
        {Control::ModeSpinlock, "Spinlock", "M", 1, 2},
    };
    std::vector<Button> out;
    for (const Spec& s : specs) {
        const Rect r{kPanelX + s.col * (kBtnW + kGap), kControlsY + s.row * (kBtnH + kGap), kBtnW, kBtnH};
        const bool active = (s.id == Control::ModeMutex && selected == SyncMode::Mutex) ||
                            (s.id == Control::ModeSpinlock && selected == SyncMode::Spinlock);
        out.push_back(Button{s.id, r, s.label, s.key, controlEnabled(s.id, l), active});
    }
    return out;
}

std::optional<Control> hitTest(const std::vector<Button>& buttons, int x, int y) {
    for (const Button& b : buttons) {
        if (b.enabled && b.rect.contains(x, y)) return b.id;
    }
    return std::nullopt;
}

Rect cellRect(Cell c) {
    return Rect{kGridX + c.x * kCell, kGridY + c.y * kCell, kCell, kCell};
}

std::optional<Cell> pixelToCell(const Grid& g, int px, int py) {
    if (px < kGridX || py < kGridY) return std::nullopt;
    const Cell c{(px - kGridX) / kCell, (py - kGridY) / kCell};
    if (!inBounds(g, c)) return std::nullopt;
    return c;
}

std::string_view stateLabel(RobotState s) {
    switch (s) {
    case RobotState::Idle: return "Libre";
    case RobotState::ToPickup: return "Hacia pickup";
    case RobotState::ToDelivery: return "Hacia entrega";
    case RobotState::ToCharge: return "Hacia recarga";
    case RobotState::Charging: return "Cargando";
    case RobotState::Waiting: return "Esperando";
    case RobotState::Stopped: return "Detenido";
    }
    return "?";
}

std::string_view lifecycleLabel(Lifecycle l) {
    switch (l) {
    case Lifecycle::Ready: return "LISTO";
    case Lifecycle::Running: return "EJECUTANDO";
    case Lifecycle::Paused: return "PAUSADO";
    case Lifecycle::Stopped: return "DETENIDO";
    }
    return "?";
}

std::string formatNsAsMs(std::uint64_t ns) {
    return fmt("%.3f ms", static_cast<double>(ns) / 1e6);
}

std::string formatAverageMs(std::uint64_t totalNs, std::uint64_t n) {
    if (n == 0) return "-";
    return fmt("%.3f ms", static_cast<double>(totalNs) / static_cast<double>(n) / 1e6);
}

std::string formatPercent(std::uint64_t num, std::uint64_t den) {
    if (den == 0) return "-";
    return fmt("%.1f %%", 100.0 * static_cast<double>(num) / static_cast<double>(den));
}

std::string formatElapsed(std::uint64_t ms) {
    return fmt("%.1f s", static_cast<double>(ms) / 1000.0);
}

bool accountingConsistent(const Metrics& m) {
    return m.submitted == m.completed + m.rejected + m.pending + m.inFlight;
}

std::vector<PanelRow> metricRows(const Snapshot& s, const SourceCapabilities& caps) {
    const Metrics& m = s.metrics;
    std::vector<PanelRow> rows;
    rows.push_back({"Pedidos enviados", std::to_string(m.submitted)});
    rows.push_back({"Pendientes", std::to_string(m.pending)});
    rows.push_back({"En curso", std::to_string(m.inFlight)});
    rows.push_back({"Completados", std::to_string(m.completed)});
    rows.push_back({"Rechazados", std::to_string(m.rejected)});
    rows.push_back({"Progreso", formatPercent(m.completed + m.rejected, m.submitted)});
    rows.push_back({"Movimientos", std::to_string(m.moves)});
    rows.push_back({"Mov. bloqueados",
                    std::to_string(m.blockedMoves) + "  (" + formatPercent(m.blockedMoves, m.moves + m.blockedMoves) + ")"});
    if (caps.deadlockMetrics) rows.push_back({"Ciclos de espera", std::to_string(m.deadlocks)});
    else rows.push_back({"Ciclos de espera", "N/D", false});
    if (caps.timingMetrics) {
        rows.push_back({"Espera recursos", formatNsAsMs(m.waitNs) + "  (prom/pedido " + formatAverageMs(m.waitNs, m.completed) + ")"});
        rows.push_back({"Espera lock inventario", formatNsAsMs(m.lockWaitNs)});
    } else {
        rows.push_back({"Espera recursos", "N/D", false});
        rows.push_back({"Espera lock inventario", "N/D", false});
    }
    rows.push_back({caps.realElapsed ? "Tiempo ejecucion" : "Tiempo simulado", formatElapsed(m.elapsedMs)});
    rows.push_back({"Sincronizacion", std::string(syncModeName(s.mode))});
    rows.push_back({"Contabilidad", accountingConsistent(m) ? "OK" : "INCONSISTENTE"});
    return rows;
}

} // namespace warehouse::presentation::ui
