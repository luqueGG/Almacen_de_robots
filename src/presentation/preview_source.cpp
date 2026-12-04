#include "preview_source.hpp"

#include <fstream>
#include <stdexcept>
#include <utility>

#include "warehouse/enum_names.hpp"

namespace warehouse::presentation {
namespace {

std::string_view lifecycleName(Lifecycle l) {
    switch (l) {
    case Lifecycle::Ready: return "ready";
    case Lifecycle::Running: return "running";
    case Lifecycle::Paused: return "paused";
    case Lifecycle::Stopped: return "stopped";
    }
    return "unknown";
}

std::ofstream openOut(const std::filesystem::path& file) {
    std::ofstream out(file, std::ios::trunc);
    if (!out) throw std::runtime_error("no se pudo escribir " + file.string());
    return out;
}

} // namespace

PreviewSource::PreviewSource(Config config, NowFn now)
    : original_(std::move(config)), selected_(original_.mode), now_(std::move(now)) {
    rebuild();
}

void PreviewSource::rebuild() {
    Config c = original_;
    c.mode = selected_;
    scenario_ = std::make_unique<PreviewScenario>(std::move(c));
    accumulated_ = {};
}

Snapshot PreviewSource::snapshot() const {
    Snapshot s = scenario_->snapshot();
    s.running = lifecycle_ == Lifecycle::Running || lifecycle_ == Lifecycle::Paused;
    s.paused = lifecycle_ == Lifecycle::Paused;
    s.mode = selected_;
    return s;
}

void PreviewSource::start() {
    if (lifecycle_ != Lifecycle::Ready) return;   // una sola vez por instancia
    lifecycle_ = Lifecycle::Running;
    last_ = now_();
    accumulated_ = {};
}

void PreviewSource::pause() {
    if (lifecycle_ == Lifecycle::Running) lifecycle_ = Lifecycle::Paused;
}

void PreviewSource::resume() {
    if (lifecycle_ != Lifecycle::Paused) return;
    lifecycle_ = Lifecycle::Running;
    last_ = now_();   // el tiempo en pausa no cuenta
}

void PreviewSource::stop() {
    if (lifecycle_ == Lifecycle::Running || lifecycle_ == Lifecycle::Paused) lifecycle_ = Lifecycle::Stopped;
}

void PreviewSource::reset() {
    stop();
    rebuild();   // fixture original (con el modo seleccionado)
    lifecycle_ = Lifecycle::Ready;
}

bool PreviewSource::selectMode(SyncMode mode) {
    if (lifecycle_ != Lifecycle::Ready) return false;
    selected_ = mode;
    rebuild();
    return true;
}

void PreviewSource::update() {
    if (lifecycle_ != Lifecycle::Running) return;
    const auto t = now_();
    accumulated_ += t - last_;
    last_ = t;
    const auto stepDur = std::chrono::milliseconds(original_.stepMs);
    int n = 0;
    while (accumulated_ >= stepDur && n < kMaxStepsPerUpdate) {
        scenario_->step();
        accumulated_ -= stepDur;
        ++n;
    }
    if (n == kMaxStepsPerUpdate && accumulated_ > stepDur) accumulated_ = stepDur;
}

void PreviewSource::saveResults(const std::filesystem::path& dir) const {
    std::filesystem::create_directories(dir);
    const Snapshot s = snapshot();
    const bool partial = lifecycle_ != Lifecycle::Stopped;

    {
        auto out = openOut(dir / "preview_metrics.csv");
        const auto& m = s.metrics;
        out << "key,value\n"
            << "source,PREVIEW\n"
            << "note,demostracion secuencial sin concurrencia; no usar como resultado experimental\n"
            << "partial," << (partial ? "yes" : "no") << '\n'
            << "lifecycle," << lifecycleName(lifecycle_) << '\n'
            << "mode," << syncModeName(s.mode) << '\n'
            << "steps," << scenario_->steps() << '\n'
            << "submitted," << m.submitted << '\n'
            << "completed," << m.completed << '\n'
            << "rejected," << m.rejected << '\n'
            << "pending," << m.pending << '\n'
            << "inFlight," << m.inFlight << '\n'
            << "moves," << m.moves << '\n'
            << "blockedMoves," << m.blockedMoves << '\n'
            << "simulatedElapsedMs," << m.elapsedMs << '\n'
            << "deadlocks,N/D\n"
            << "waitNs,N/D\n"
            << "lockWaitNs,N/D\n";
    }
    {
        auto out = openOut(dir / "preview_robots.csv");
        out << "id,x,y,state,battery,orderId,carrying,routeLength\n";
        for (const auto& r : s.robots) {
            out << r.id << ',' << r.position.x << ',' << r.position.y << ',' << robotStateName(r.state) << ','
                << r.battery << ',' << r.orderId << ',' << (r.carrying ? 1 : 0) << ',' << r.route.size() << '\n';
        }
    }
    {
        auto out = openOut(dir / "preview_inventory.csv");
        out << "sku,pickupX,pickupY,stock\n";
        for (const auto& p : s.inventory) {
            out << p.sku << ',' << p.pickup.x << ',' << p.pickup.y << ',' << p.stock << '\n';
        }
    }
}

} // namespace warehouse::presentation
