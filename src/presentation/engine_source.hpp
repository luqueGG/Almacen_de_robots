#pragma once

#include "simulation_source.hpp"
#include "warehouse/engine.hpp"

namespace warehouse::presentation {

class EngineSource final : public SimulationSource {
public:
    explicit EngineSource(Config config);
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
    SourceCapabilities capabilities() const override { return {true, true, true}; }
    std::string_view label() const override { return "ENGINE"; }

private:
    void rebuild(SyncMode mode);

    Config original_;
    std::unique_ptr<Engine> engine_;
    Lifecycle lifecycle_{Lifecycle::Ready};
};

} // namespace warehouse::presentation
