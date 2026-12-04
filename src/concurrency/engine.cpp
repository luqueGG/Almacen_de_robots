#include "engine_impl.hpp"

#include <algorithm>
#include <stdexcept>

#include "warehouse/config_io.hpp"

namespace warehouse {
namespace {

Config validated(Config config) {
    const auto errors = validateConfig(config);
    if (!errors.empty()) {
        std::string message = "configuracion invalida";
        for (const auto& error : errors) message += "\n  - " + error;
        throw ConfigError(message);
    }
    return config;
}

} // namespace

Engine::Impl::Impl(Config source)
    : config(validated(std::move(source))), inventory(config.inventory, config.mode) {
    for (std::size_t id = 0; id < robots.size(); ++id) {
        robots[id].view.id = static_cast<int>(id);
        robots[id].view.position = config.starts[id];
    }
    for (const auto& order : config.orders) ids.insert(order.id);
    mapStations();
}

void Engine::Impl::start() {
    std::lock_guard control(controls);
    {
        std::shared_lock gate(snapshotGate);
        std::lock_guard lock(state);
        if (started) return;
        orders.initialize(config.orders);
        started = running = true;
        startedAt = activeSince = Clock::now();
        submitted.store(config.orders.size(), std::memory_order_relaxed);
        interrupted.store(false);
    }
    try {
        consumer = std::jthread([this] {
            try { messages.consume(); }
            catch (...) { reportFailure(-1, std::current_exception()); }
        });
        for (std::size_t id = 0; id < workers.size(); ++id) {
            workers[id] = std::jthread([this, id] { worker(static_cast<int>(id)); });
        }
    } catch (...) {
        halt();
        join();
        throw;
    }
}

void Engine::Impl::pause() {
    std::lock_guard control(controls);
    std::unique_lock lock(state);
    if (!running || paused) return;
    activeTime = elapsed();
    paused = true;
    interrupted.store(true);
    orders.wake();
    stateChanged.notify_all();
    stateChanged.wait(lock, [&] {
        return !running || std::all_of(robots.begin(), robots.end(),
                                      [](const Robot& robot) { return robot.parked; });
    });
}

void Engine::Impl::resume() {
    std::lock_guard control(controls);
    std::lock_guard lock(state);
    if (!running || !paused) return;
    // Each worker will acknowledge this new epoch independently on the next pause.
    for (auto& robot : robots) robot.parked = false;
    activeSince = Clock::now();
    paused = false;
    interrupted.store(false);
    stateChanged.notify_all();
}

void Engine::Impl::halt() {
    std::lock_guard lock(state);
    if (!running) return;
    activeTime = elapsed();
    running = paused = false;
    interrupted.store(true);
    orders.close();
    stateChanged.notify_all();
}

void Engine::Impl::join() {
    for (auto& worker : workers) {
        if (worker.joinable()) worker.join();
    }
    messages.close();
    if (consumer.joinable()) consumer.join();
}

void Engine::Impl::stop() {
    std::lock_guard control(controls);
    {
        std::lock_guard lock(state);
        if (!started) {
            started = true;
            for (auto& robot : robots) robot.view.state = RobotState::Stopped;
        }
    }
    halt();
    join();
    if (const auto error = std::exchange(failure, {})) std::rethrow_exception(error);
}

bool Engine::Impl::submit(Order order) {
    std::shared_lock gate(snapshotGate);
    std::lock_guard lock(state);
    if (!running || order.id == 0 ||
        std::none_of(config.inventory.begin(), config.inventory.end(),
                     [&](const Product& product) { return product.sku == order.sku; })) return false;
    const auto [entry, inserted] = ids.insert(order.id);
    if (!inserted) return false;
    try { orders.push(std::move(order)); }
    catch (...) { ids.erase(entry); throw; }
    submitted.fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool Engine::Impl::checkpoint(int id) {
    std::unique_lock lock(state);
    auto& robot = at(id);
    while (running && paused) {
        robot.parked = true;
        stateChanged.notify_all();
        stateChanged.wait(lock);
    }
    robot.parked = false;
    return running;
}

bool Engine::Impl::delay(int id, Duration duration) {
    std::unique_lock lock(state);
    const auto deadline = elapsed() + duration;
    while (running) {
        if (paused) {
            lock.unlock();
            if (!checkpoint(id)) return false;
            lock.lock();
        } else {
            const auto left = deadline - elapsed();
            if (left <= Duration::zero()) return true;
            stateChanged.wait_for(lock, left, [&] { return paused || !running; });
        }
    }
    return false;
}

bool Engine::Impl::claim(int id) {
    std::shared_lock gate(snapshotGate);
    std::lock_guard lock(state);
    auto& robot = at(id);
    if (!running || paused || robot.relocate.load()) return false;
    robot.order = orders.pop();
    if (!robot.order) return false;
    robot.assignedAt = elapsed();
    robot.view.orderId = robot.order->id;
    robot.view.state = RobotState::ToPickup;
    event(id, "assigned", robot.order->sku);
    return true;
}

void Engine::Impl::runRobot(int id) {
    while (checkpoint(id)) {
        if (recover(id, RobotState::Idle)) {
            delay(id, std::chrono::milliseconds(config.stepMs));
            continue;
        }
        if (yieldingToAnother(id)) {
            waitForResource(id, std::chrono::milliseconds(config.stepMs));
            continue;
        }
        if (claim(id)) {
            fulfill(id);
            continue;
        }
        orders.wait([&] { return interrupted.load() || at(id).relocate.load(); });
    }
}

void Engine::Impl::worker(int id) noexcept {
    try { runRobot(id); }
    catch (...) { reportFailure(id, std::current_exception()); }
    try {
        std::lock_guard lock(state);
        auto& robot = at(id);
        robot.view.state = RobotState::Stopped;
        robot.view.route.clear();
        releaseStation(robot);
    } catch (...) {
        reportFailure(id, std::current_exception());
    }
}

void Engine::Impl::reportFailure(int id, std::exception_ptr error) noexcept {
    try {
        std::shared_lock gate(snapshotGate);
        std::lock_guard lock(state);
        if (failure) return;
        failure = error;
        try {
            std::rethrow_exception(error);
        } catch (const std::exception& exception) {
            failureMessage = exception.what();
        } catch (...) {
            failureMessage = "excepcion desconocida";
        }
        event(id, "error", failureMessage);
    } catch (...) {
        // Cancellation must still proceed if the diagnostic cannot be allocated.
    }
    halt();
}

Engine::Impl::Duration Engine::Impl::elapsed() const {
    return running && !paused ? activeTime + (Clock::now() - activeSince) : activeTime;
}

void Engine::Impl::event(int id, std::string_view type, std::string detail) {
    messages.post(startedAt, id, id < 0 ? 0 : at(id).view.orderId, type, std::move(detail));
}

Snapshot Engine::Impl::copySnapshot() const {
    Snapshot result;
    result.grid = config.grid;
    result.inventory = inventory.copy();
    result.mode = config.mode;
    result.running = running;
    result.paused = paused;
    auto& metrics = result.metrics;
    metrics.pending = orders.size();
    for (const auto& robot : robots) {
        result.robots.push_back(robot.view);
        if (robot.order) ++metrics.inFlight;
    }
    metrics.submitted = submitted.load(std::memory_order_relaxed);
    metrics.completed = completed.load(std::memory_order_relaxed);
    metrics.rejected = rejected.load(std::memory_order_relaxed);
    metrics.moves = moves.load(std::memory_order_relaxed);
    metrics.blockedMoves = blockedMoves.load(std::memory_order_relaxed);
    metrics.deadlocks = deadlocks.load(std::memory_order_relaxed);
    metrics.waitNs = waitNs.load(std::memory_order_relaxed);
    metrics.lockWaitNs = lockWaitNs.load(std::memory_order_relaxed);
    metrics.elapsedMs = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(elapsed()).count());
    return result;
}

Snapshot Engine::Impl::snapshot() const {
    std::unique_lock gate(snapshotGate);
    std::lock_guard lock(state);
    return copySnapshot();
}

Engine::Engine(Config config) : impl_(std::make_unique<Impl>(std::move(config))) {}
Engine::~Engine() {
    try { stop(); } catch (...) {} // Explicit stop reports worker failures after joining.
}
void Engine::start() { impl_->start(); }
void Engine::pause() { impl_->pause(); }
void Engine::resume() { impl_->resume(); }
void Engine::stop() { impl_->stop(); }
bool Engine::submit(Order order) { return impl_->submit(std::move(order)); }
Snapshot Engine::snapshot() const { return impl_->snapshot(); }
Config loadConfig(const std::filesystem::path& file) { return readConfigFile(file); }

} // namespace warehouse
