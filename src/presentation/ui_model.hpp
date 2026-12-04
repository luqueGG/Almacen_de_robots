// Modelo de interfaz sin Raylib: geometria de la ventana, botones y su
// habilitacion segun el ciclo de vida, y textos del panel de metricas.
// Separado del renderer para poder probarlo sin entorno grafico.
// Los textos son ASCII porque la fuente por defecto de Raylib no tiene tildes.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "simulation_source.hpp"
#include "warehouse/contracts.hpp"

namespace warehouse::presentation::ui {

inline constexpr int kWindowW = 1280;
inline constexpr int kWindowH = 720;
inline constexpr int kCell = 32;            // px por celda
inline constexpr int kGridX = 24;           // origen de la cuadricula en pantalla
inline constexpr int kGridY = 84;
inline constexpr int kPanelX = 688;         // panel lateral
inline constexpr int kPanelW = kWindowW - kPanelX - 16;

struct Rect {
    int x{}, y{}, w{}, h{};
    bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

enum class Control { Start, Pause, Resume, Stop, Reset, Save, Quit, ModeMutex, ModeSpinlock };

struct Button {
    Control id;
    Rect rect;
    std::string_view label;
    std::string_view shortcut;   // texto de la tecla
    bool enabled;
    bool active;                 // seleccionado (selector de modo)
};

// Habilitacion por ciclo de vida: Start solo en Ready, Pause en Running,
// Resume en Paused, Stop en Running/Paused, selector de modo solo en Ready.
// Reset, Save y Quit siempre.
bool controlEnabled(Control c, Lifecycle l);

std::vector<Button> layoutControls(Lifecycle l, SyncMode selected);

// Boton habilitado bajo (x, y), si lo hay.
std::optional<Control> hitTest(const std::vector<Button>& buttons, int x, int y);

// Celda -> esquina superior izquierda en pantalla, y viceversa.
Rect cellRect(Cell c);
std::optional<Cell> pixelToCell(const Grid& g, int px, int py);

std::string_view stateLabel(RobotState s);
std::string_view lifecycleLabel(Lifecycle l);

// Formatos con unidades y denominadores cero manejados.
std::string formatNsAsMs(std::uint64_t ns);                         // "12.345 ms"
std::string formatAverageMs(std::uint64_t totalNs, std::uint64_t n); // "-" si n == 0
std::string formatPercent(std::uint64_t num, std::uint64_t den);    // "-" si den == 0
std::string formatElapsed(std::uint64_t ms);                        // "12.3 s"

// submitted == completed + rejected + pending + inFlight
bool accountingConsistent(const Metrics& m);

struct PanelRow {
    std::string label;
    std::string value;
    bool available{true};   // false -> la GUI lo pinta atenuado ("N/D")
};

std::vector<PanelRow> metricRows(const Snapshot& s, const SourceCapabilities& caps);

} // namespace warehouse::presentation::ui
