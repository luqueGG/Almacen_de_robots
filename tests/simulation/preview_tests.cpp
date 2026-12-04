// Pruebas sin GUI de la fuente de demostracion (PreviewScenario/PreviewSource)
// y del modelo de interfaz. Reloj inyectado: ningun resultado depende de sleeps.
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "app.hpp"
#include "preview_scenario.hpp"
#include "preview_source.hpp"
#include "test_support.hpp"
#include "ui_model.hpp"
#include "warehouse/config_io.hpp"
#include "warehouse/geometry.hpp"

#ifndef WAREHOUSE_SOURCE_DIR
#error "WAREHOUSE_SOURCE_DIR debe definirse desde CMake"
#endif
#ifndef WAREHOUSE_TEST_TMP
#error "WAREHOUSE_TEST_TMP debe definirse desde CMake"
#endif

using namespace warehouse;
using namespace warehouse::presentation;
namespace fs = std::filesystem;

namespace {

Config fixtureConfig() {
    static const Config c = readConfigFile(fs::path(WAREHOUSE_SOURCE_DIR) / "data" / "warehouse.json");
    return c;
}

int totalStock(const Snapshot& s) {
    int t = 0;
    for (const auto& p : s.inventory) t += p.stock;
    return t;
}

// Invariantes que todo snapshot de la demo debe cumplir.
void checkInvariants(const Snapshot& prev, const Snapshot& cur, int initialStock) {
    const auto& m = cur.metrics;
    CHECK(ui::accountingConsistent(m));
    for (const auto& p : cur.inventory) CHECK(p.stock >= 0);
    int carrying = 0;
    for (std::size_t i = 0; i < cur.robots.size(); ++i) {
        const auto& r = cur.robots[i];
        CHECK(r.battery >= 0 && r.battery <= 100);
        CHECK(warehouse::walkable(cur.grid, r.position));
        if (r.carrying) { ++carrying; CHECK(r.orderId != 0); }
        // Movimiento discreto: a lo sumo una celda cardinal por paso.
        const auto& p = prev.robots[i].position;
        CHECK(std::abs(r.position.x - p.x) + std::abs(r.position.y - p.y) <= 1);
        for (std::size_t j = i + 1; j < cur.robots.size(); ++j) {
            const auto& o = cur.robots[j];
            CHECK(!(r.position == o.position));   // nunca dos robots en una celda
            // Ni intercambio simultaneo de posiciones.
            CHECK(!(r.position == prev.robots[j].position && o.position == prev.robots[i].position));
        }
    }
    // Conservacion: stock inicial = stock actual + transportadas + entregadas.
    CHECK_EQ(initialStock, totalStock(cur) + carrying + static_cast<int>(m.completed));
}

// Reloj manual para PreviewSource.
struct FakeClock {
    PreviewSource::Clock::time_point t{};
    void advanceMs(int ms) { t += std::chrono::milliseconds(ms); }
    PreviewSource::NowFn fn() { return [this] { return t; }; }
};

std::string readFile(const fs::path& p) {
    std::ifstream in(p);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

// ---------------------------------------------------------------- escenario

TEST_CASE("escenario: estado inicial coincide con la configuracion") {
    const Config c = fixtureConfig();
    PreviewScenario sc(c);
    const Snapshot s = sc.snapshot();
    CHECK_EQ(s.robots.size(), std::size_t{4});
    for (int i = 0; i < 4; ++i) {
        CHECK_EQ(s.robots[static_cast<std::size_t>(i)].id, i);
        CHECK_EQ(s.robots[static_cast<std::size_t>(i)].position, c.starts[static_cast<std::size_t>(i)]);
        CHECK_EQ(s.robots[static_cast<std::size_t>(i)].battery, 100);
    }
    CHECK_EQ(s.metrics.submitted, c.orders.size());
    CHECK_EQ(s.metrics.pending, c.orders.size());
    CHECK_EQ(s.metrics.elapsedMs, std::uint64_t{0});
    CHECK(s.grid.cells == c.grid.cells);
}

TEST_CASE("escenario: invariantes en cada paso y finalizacion de todos los pedidos") {
    const Config c = fixtureConfig();
    PreviewScenario sc(c);
    int initial = 0;
    for (const auto& p : c.inventory) initial += p.stock;
    Snapshot prev = sc.snapshot();
    bool sawCharging = false, sawWaiting = false;
    int finishedAt = -1;
    for (int i = 0; i < 3000; ++i) {
        sc.step();
        const Snapshot cur = sc.snapshot();
        checkInvariants(prev, cur, initial);
        for (const auto& r : cur.robots) {
            sawCharging = sawCharging || r.state == RobotState::Charging;
            sawWaiting = sawWaiting || r.state == RobotState::Waiting;
        }
        if (finishedAt < 0 && cur.metrics.pending == 0 && cur.metrics.inFlight == 0) finishedAt = i;
        prev = cur;
    }
    CHECK(finishedAt > 0);
    const auto& m = prev.metrics;
    CHECK_EQ(m.completed + m.rejected, m.submitted);
    // MOTOR: 3 pedidos con stock 2; BATERIA: 2 pedidos con stock 1.
    CHECK_EQ(m.rejected, std::uint64_t{2});
    CHECK_EQ(m.completed, std::uint64_t{14});
    CHECK(sawCharging);   // la recarga preventiva se ejercita
    (void)sawWaiting;
    // Al terminar, los robots liberan las estaciones y quedan libres.
    for (const auto& r : prev.robots) {
        CHECK(r.state == RobotState::Idle || r.state == RobotState::Charging);
        CHECK(!r.carrying);
    }
}

TEST_CASE("escenario: determinista (dos instancias, misma secuencia)") {
    PreviewScenario a(fixtureConfig()), b(fixtureConfig());
    for (int i = 0; i < 800; ++i) {
        a.step();
        b.step();
        const Snapshot sa = a.snapshot(), sb = b.snapshot();
        for (std::size_t r = 0; r < 4; ++r) {
            CHECK_EQ(sa.robots[r].position, sb.robots[r].position);
            CHECK_EQ(sa.robots[r].battery, sb.robots[r].battery);
            CHECK(sa.robots[r].route == sb.robots[r].route);
        }
        CHECK_EQ(sa.metrics.moves, sb.metrics.moves);
        CHECK_EQ(sa.metrics.blockedMoves, sb.metrics.blockedMoves);
    }
}

TEST_CASE("escenario: rutas mostradas son validas desde la posicion actual") {
    PreviewScenario sc(fixtureConfig());
    for (int i = 0; i < 400; ++i) {
        sc.step();
        for (const auto& r : sc.snapshot().robots) {
            Cell p = r.position;
            for (const Cell& c : r.route) {
                CHECK(warehouse::walkable(sc.config().grid, c));
                CHECK_EQ(std::abs(c.x - p.x) + std::abs(c.y - p.y), 1);
                p = c;
            }
        }
    }
}

TEST_CASE("escenario: la preview no inventa metricas de tiempo ni deadlocks") {
    PreviewScenario sc(fixtureConfig());
    for (int i = 0; i < 500; ++i) sc.step();
    const auto m = sc.snapshot().metrics;
    CHECK_EQ(m.waitNs, std::uint64_t{0});
    CHECK_EQ(m.lockWaitNs, std::uint64_t{0});
    CHECK_EQ(m.deadlocks, std::uint64_t{0});
    CHECK_EQ(m.elapsedMs, std::uint64_t{500} * 150u);   // tiempo simulado = pasos * stepMs
    PreviewSource src(fixtureConfig());
    const auto caps = src.capabilities();
    CHECK(!caps.timingMetrics && !caps.deadlockMetrics && !caps.realElapsed);
    CHECK_EQ(src.label(), std::string_view{"PREVIEW"});
}

// ------------------------------------------------------------ ciclo de vida

TEST_CASE("source: no avanza antes de start y respeta stepMs") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    CHECK(src.lifecycle() == Lifecycle::Ready);
    clk.advanceMs(10000);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{0});
    CHECK(!src.snapshot().running);
    src.start();
    CHECK(src.lifecycle() == Lifecycle::Running);
    CHECK(src.snapshot().running && !src.snapshot().paused);
    clk.advanceMs(149);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{0});
    clk.advanceMs(1);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{1});
    clk.advanceMs(300);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{3});
}

TEST_CASE("source: limite de pasos por frame descarta el atraso") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    src.start();
    clk.advanceMs(150 * 100);
    src.update();
    CHECK_EQ(src.steps(), static_cast<std::uint64_t>(PreviewSource::kMaxStepsPerUpdate));
    src.update();   // sin tiempo nuevo: como mucho un paso residual
    CHECK(src.steps() <= static_cast<std::uint64_t>(PreviewSource::kMaxStepsPerUpdate) + 1);
}

TEST_CASE("source: pausa congela el estado y el tiempo en pausa no cuenta") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    src.start();
    clk.advanceMs(450);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{3});
    src.pause();
    CHECK(src.lifecycle() == Lifecycle::Paused);
    CHECK(src.snapshot().paused && src.snapshot().running);
    const Snapshot frozen = src.snapshot();
    clk.advanceMs(5000);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{3});
    CHECK_EQ(src.snapshot().metrics.moves, frozen.metrics.moves);
    src.resume();
    CHECK(src.lifecycle() == Lifecycle::Running);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{3});   // los 5 s de pausa no generan pasos
    clk.advanceMs(150);
    src.update();
    CHECK_EQ(src.steps(), std::uint64_t{4});
}

TEST_CASE("source: stop es idempotente y start solo una vez por instancia") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    src.start();
    clk.advanceMs(300);
    src.update();
    src.stop();
    src.stop();
    CHECK(src.lifecycle() == Lifecycle::Stopped);
    CHECK(!src.snapshot().running);
    const auto steps = src.steps();
    src.start();   // ignorado: hace falta reset
    clk.advanceMs(3000);
    src.update();
    CHECK(src.lifecycle() == Lifecycle::Stopped);
    CHECK_EQ(src.steps(), steps);
    src.resume();   // ignorado
    CHECK(src.lifecycle() == Lifecycle::Stopped);
}

TEST_CASE("source: reset restaura el fixture original") {
    FakeClock clk;
    const Config c = fixtureConfig();
    PreviewSource src(c, clk.fn());
    const Snapshot initial = src.snapshot();
    src.start();
    for (int i = 0; i < 200; ++i) { clk.advanceMs(150); src.update(); }
    CHECK(src.snapshot().metrics.moves > 0);
    src.reset();
    CHECK(src.lifecycle() == Lifecycle::Ready);
    CHECK_EQ(src.steps(), std::uint64_t{0});
    const Snapshot s = src.snapshot();
    CHECK_EQ(s.metrics.moves, std::uint64_t{0});
    CHECK_EQ(s.metrics.pending, c.orders.size());
    for (std::size_t i = 0; i < s.inventory.size(); ++i) CHECK_EQ(s.inventory[i].stock, initial.inventory[i].stock);
    for (std::size_t i = 0; i < 4; ++i) CHECK_EQ(s.robots[i].position, c.starts[i]);
    src.start();
    CHECK(src.lifecycle() == Lifecycle::Running);
}

TEST_CASE("source: modo solo seleccionable antes de iniciar y se conserva al reiniciar") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    CHECK(src.snapshot().mode == SyncMode::Mutex);
    CHECK(src.selectMode(SyncMode::Spinlock));
    CHECK(src.snapshot().mode == SyncMode::Spinlock);
    src.start();
    CHECK(!src.selectMode(SyncMode::Mutex));
    CHECK(src.snapshot().mode == SyncMode::Spinlock);
    src.pause();
    CHECK(!src.selectMode(SyncMode::Mutex));
    src.reset();
    CHECK(src.snapshot().mode == SyncMode::Spinlock);
    CHECK(src.selectMode(SyncMode::Mutex));
}

TEST_CASE("source: saveResults marca snapshot parcial o exportacion final") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    const fs::path dir = fs::path(WAREHOUSE_TEST_TMP) / "preview_save";
    fs::remove_all(dir);
    src.start();
    clk.advanceMs(600);
    src.update();
    src.saveResults(dir);
    std::string metrics = readFile(dir / "preview_metrics.csv");
    CHECK(metrics.find("source,PREVIEW") != std::string::npos);
    CHECK(metrics.find("partial,yes") != std::string::npos);
    CHECK(metrics.find("lockWaitNs,N/D") != std::string::npos);
    src.stop();
    src.saveResults(dir);
    metrics = readFile(dir / "preview_metrics.csv");
    CHECK(metrics.find("partial,no") != std::string::npos);
    const std::string robots = readFile(dir / "preview_robots.csv");
    CHECK(std::count(robots.begin(), robots.end(), '\n') == 5);   // cabecera + 4 robots
    CHECK(fs::exists(dir / "preview_inventory.csv"));
}

TEST_CASE("controles: applyControl respeta el ciclo de vida") {
    FakeClock clk;
    PreviewSource src(fixtureConfig(), clk.fn());
    const fs::path dir = fs::path(WAREHOUSE_TEST_TMP) / "preview_ctrl";
    auto r = applyControl(src, ui::Control::Pause, dir);
    CHECK(src.lifecycle() == Lifecycle::Ready);
    CHECK(r.status.find("no disponible") != std::string::npos);
    applyControl(src, ui::Control::ModeSpinlock, dir);
    CHECK(src.snapshot().mode == SyncMode::Spinlock);
    applyControl(src, ui::Control::Start, dir);
    CHECK(src.lifecycle() == Lifecycle::Running);
    r = applyControl(src, ui::Control::ModeMutex, dir);
    CHECK(src.snapshot().mode == SyncMode::Spinlock);
    applyControl(src, ui::Control::Pause, dir);
    CHECK(src.lifecycle() == Lifecycle::Paused);
    r = applyControl(src, ui::Control::Save, dir);
    CHECK(r.status.find("PARCIAL") != std::string::npos);
    applyControl(src, ui::Control::Resume, dir);
    applyControl(src, ui::Control::Stop, dir);
    CHECK(src.lifecycle() == Lifecycle::Stopped);
    r = applyControl(src, ui::Control::Save, dir);
    CHECK(r.status.find("exportacion final") != std::string::npos);
    applyControl(src, ui::Control::Reset, dir);
    CHECK(src.lifecycle() == Lifecycle::Ready);
    r = applyControl(src, ui::Control::Quit, dir);
    CHECK(r.quit);
}

// --------------------------------------------------------------- modelo UI

TEST_CASE("ui: habilitacion de controles por estado") {
    using ui::Control;
    using ui::controlEnabled;
    CHECK(controlEnabled(Control::Start, Lifecycle::Ready));
    CHECK(!controlEnabled(Control::Start, Lifecycle::Running));
    CHECK(!controlEnabled(Control::Start, Lifecycle::Stopped));
    CHECK(controlEnabled(Control::Pause, Lifecycle::Running));
    CHECK(!controlEnabled(Control::Pause, Lifecycle::Paused));
    CHECK(controlEnabled(Control::Resume, Lifecycle::Paused));
    CHECK(controlEnabled(Control::Stop, Lifecycle::Paused));
    CHECK(!controlEnabled(Control::Stop, Lifecycle::Ready));
    CHECK(controlEnabled(Control::ModeSpinlock, Lifecycle::Ready));
    CHECK(!controlEnabled(Control::ModeSpinlock, Lifecycle::Running));
    for (auto l : {Lifecycle::Ready, Lifecycle::Running, Lifecycle::Paused, Lifecycle::Stopped}) {
        CHECK(controlEnabled(Control::Reset, l));
        CHECK(controlEnabled(Control::Save, l));
        CHECK(controlEnabled(Control::Quit, l));
    }
}

TEST_CASE("ui: botones dentro de la ventana, sin solaparse, hitTest ignora deshabilitados") {
    const auto buttons = ui::layoutControls(Lifecycle::Running, SyncMode::Mutex);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const auto& a = buttons[i].rect;
        CHECK(a.x >= ui::kPanelX && a.x + a.w <= ui::kWindowW && a.y >= 0 && a.y + a.h <= ui::kWindowH);
        for (std::size_t j = i + 1; j < buttons.size(); ++j) {
            const auto& b = buttons[j].rect;
            CHECK(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
        }
    }
    for (const auto& b : buttons) {
        const auto hit = ui::hitTest(buttons, b.rect.x + 2, b.rect.y + 2);
        if (b.enabled) { CHECK(hit.has_value()); CHECK(*hit == b.id); }
        else CHECK(!hit.has_value());
        if (b.id == ui::Control::ModeMutex) CHECK(b.active);
    }
    CHECK(!ui::hitTest(buttons, 5, 5).has_value());
}

TEST_CASE("ui: la cuadricula 20x16 cabe en la ventana 1280x720 junto al panel") {
    const Grid g = fixtureConfig().grid;
    CHECK_EQ(g.width * ui::kCell, 640);
    CHECK_EQ(g.height * ui::kCell, 512);
    CHECK(ui::kGridX + g.width * ui::kCell < ui::kPanelX);
    CHECK(ui::kGridY + g.height * ui::kCell < ui::kWindowH);
    CHECK_EQ(*ui::pixelToCell(g, ui::kGridX, ui::kGridY), (Cell{0, 0}));
    CHECK_EQ(*ui::pixelToCell(g, ui::kGridX + 639, ui::kGridY + 511), (Cell{19, 15}));
    CHECK(!ui::pixelToCell(g, ui::kGridX + 640, ui::kGridY).has_value());
    CHECK(!ui::pixelToCell(g, 0, 0).has_value());
}

TEST_CASE("ui: formatos con unidades y denominador cero") {
    CHECK_EQ(ui::formatPercent(1, 0), std::string("-"));
    CHECK_EQ(ui::formatPercent(1, 4), std::string("25.0 %"));
    CHECK_EQ(ui::formatAverageMs(123, 0), std::string("-"));
    CHECK_EQ(ui::formatAverageMs(3000000, 2), std::string("1.500 ms"));
    CHECK_EQ(ui::formatNsAsMs(1234567), std::string("1.235 ms"));
    CHECK_EQ(ui::formatElapsed(1500), std::string("1.5 s"));
}

TEST_CASE("ui: panel muestra N/D para metricas no medidas y valores si lo son") {
    Snapshot s;
    s.metrics.submitted = 5;
    s.metrics.completed = 2;
    s.metrics.pending = 3;
    s.metrics.waitNs = 2000000;
    s.metrics.lockWaitNs = 1000;
    s.metrics.deadlocks = 1;
    auto find = [](const std::vector<ui::PanelRow>& rows, const std::string& label) {
        for (const auto& r : rows) if (r.label == label) return r;
        throw testing::Failure("fila no encontrada: " + label);
    };
    const auto preview = ui::metricRows(s, SourceCapabilities{});
    CHECK_EQ(find(preview, "Ciclos de espera").value, std::string("N/D"));
    CHECK(!find(preview, "Espera lock inventario").available);
    CHECK_EQ(find(preview, "Contabilidad").value, std::string("OK"));
    find(preview, "Tiempo simulado");
    const auto engine = ui::metricRows(s, SourceCapabilities{true, true, true});
    CHECK_EQ(find(engine, "Ciclos de espera").value, std::string("1"));
    CHECK(find(engine, "Espera recursos").value.find("2.000 ms") != std::string::npos);
    find(engine, "Tiempo ejecucion");
    s.metrics.pending = 1;   // 5 != 2 + 0 + 1 + 0
    CHECK_EQ(find(ui::metricRows(s, SourceCapabilities{}), "Contabilidad").value, std::string("INCONSISTENTE"));
    CHECK_EQ(find(ui::metricRows(Snapshot{}, SourceCapabilities{}), "Progreso").value, std::string("-"));
}

TEST_MAIN()
