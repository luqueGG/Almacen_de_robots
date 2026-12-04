// Adaptador de DEMOSTRACION (fase 1): implementa SimulationSource sobre
// PreviewScenario, avanzando pasos discretos desde update() en el hilo de la
// GUI. Sin hilos ni locks. El reloj es inyectable para pruebas deterministas.
#pragma once

#include <chrono>
#include <functional>
#include <memory>

#include "preview_scenario.hpp"
#include "simulation_source.hpp"

namespace warehouse::presentation {

class PreviewSource final : public SimulationSource {
public:
    using Clock = std::chrono::steady_clock;
    using NowFn = std::function<Clock::time_point()>;

    // Pasos maximos por update(): si la GUI se retrasa, se descarta el atraso
    // en lugar de "saltar" muchas celdas en un frame.
    static constexpr int kMaxStepsPerUpdate = 4;

    explicit PreviewSource(Config config, NowFn now = [] { return Clock::now(); });

    Snapshot snapshot() const override;
    void start() override;
    void pause() override;
    void resume() override;
    void stop() override;
    void reset() override;
    void saveResults(const std::filesystem::path& directory) const override;
    bool selectMode(SyncMode mode) override;
    void update() override;
    Lifecycle lifecycle() const override { return lifecycle_; }
    SourceCapabilities capabilities() const override { return {}; }   // nada medido de verdad
    std::string_view label() const override { return "PREVIEW"; }

    std::uint64_t steps() const { return scenario_->steps(); }

private:
    void rebuild();

    Config original_;
    SyncMode selected_;
    std::unique_ptr<PreviewScenario> scenario_;
    Lifecycle lifecycle_{Lifecycle::Ready};
    NowFn now_;
    Clock::time_point last_{};
    Clock::duration accumulated_{};
};

} // namespace warehouse::presentation
