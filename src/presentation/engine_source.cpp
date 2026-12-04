#include "engine_source.hpp"

#include <utility>

namespace warehouse::presentation {

EngineSource::EngineSource(Config config) : original_(std::move(config)) {
    rebuild(original_.mode);
}

Snapshot EngineSource::snapshot() const { return engine_->snapshot(); }

void EngineSource::start() {
    if (lifecycle_ != Lifecycle::Ready) return;
    engine_->start();
    lifecycle_ = Lifecycle::Running;
}

void EngineSource::pause() {
    if (lifecycle_ != Lifecycle::Running) return;
    engine_->pause();
    lifecycle_ = Lifecycle::Paused;
}

void EngineSource::resume() {
    if (lifecycle_ != Lifecycle::Paused) return;
    engine_->resume();
    lifecycle_ = Lifecycle::Running;
}

void EngineSource::stop() {
    if (lifecycle_ == Lifecycle::Ready || lifecycle_ == Lifecycle::Stopped) return;
    lifecycle_ = Lifecycle::Stopped;
    engine_->stop();
}

void EngineSource::reset() {
    stop();
    rebuild(original_.mode);
}

void EngineSource::saveResults(const std::filesystem::path& directory) const {
    engine_->saveResults(directory);
}

bool EngineSource::selectMode(SyncMode mode) {
    if (lifecycle_ != Lifecycle::Ready) return false;
    if (original_.mode != mode) rebuild(mode);
    return true;
}

void EngineSource::update() {
    if ((lifecycle_ == Lifecycle::Running || lifecycle_ == Lifecycle::Paused) && !snapshot().running) stop();
}

void EngineSource::rebuild(SyncMode mode) {
    auto config = original_;
    config.mode = mode;
    engine_ = std::make_unique<Engine>(std::move(config));
    original_.mode = mode;
    lifecycle_ = Lifecycle::Ready;
}

} // namespace warehouse::presentation
