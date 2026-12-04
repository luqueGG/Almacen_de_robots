#pragma once

#include <exception>
#include <shared_mutex>
#include <unordered_set>

#include "resources.hpp"
#include "warehouse/engine.hpp"

namespace warehouse {

struct Engine::Impl {
    using Clock = concurrency::Clock;
    using Duration = Clock::duration;

    struct Robot {
        RobotView view;
        std::optional<Order> order;
        bool parked{};
        std::optional<Cell> station;
        std::optional<concurrency::Permit> permit;
        std::optional<Cell> detour;
        int blocker{-1};
        unsigned age{};
        std::uint64_t steps{};
        Duration assignedAt{};
        std::atomic<bool> relocate{};
    };

    explicit Impl(Config config);
    void start();
    void pause();
    void resume();
    void stop();
    bool submit(Order order);
    Snapshot snapshot() const;
    Snapshot copySnapshot() const;
    void save(const std::filesystem::path& directory) const;

    void worker(int id) noexcept;
    void runRobot(int id);
    Robot& at(int id) { return robots[static_cast<std::size_t>(id)]; }
    const Robot& at(int id) const { return robots[static_cast<std::size_t>(id)]; }
    bool checkpoint(int id);
    bool delay(int id, Duration duration);
    bool claim(int id);
    void halt();
    void join();
    void reportFailure(int id, std::exception_ptr error) noexcept;
    Duration elapsed() const;
    void event(int id, std::string_view type, std::string detail = {});

    enum class Travel { Reached, Interrupted, Battery, LostStation };
    Travel travel(int id, Cell destination, int reserve, bool station = false);
    bool move(int id, Cell from, const std::vector<Cell>& route, RobotState phase,
              std::optional<Cell> requiredStation = {}, bool escaping = false);
    bool waitForResource(int id, Duration duration);
    void mapStations();
    void resolveWaits(int id);
    bool yieldingToAnother(int id);
    bool recover(int id, RobotState phase);
    void block(int id, int owner, RobotState phase, bool movement = true);
    void watchdog(int id, Duration since, std::string_view activity, int steps = 24);
    void releaseStation(Robot& robot);
    bool leaveStation(int id);
    std::optional<Cell> reserveStation(int id, Tile type);
    bool charge(int id);
    void fulfill(int id);
    void finish(int id, bool delivered, std::string reason = {});
    std::vector<Cell> obstacles(int id) const;
    int cellOwner(Cell cell, int except) const;
    int chargeDistance(Cell cell) const;
    int deliveryBudget(Cell pickup) const;
    std::size_t index(Cell cell) const;

    const Config config;
    concurrency::Inventory inventory;
    concurrency::OrderMonitor orders;
    concurrency::Messages messages;
    concurrency::StationSemaphore chargers{2}, deliveries{2};
    std::vector<Cell> chargeCells, deliveryCells;
    std::vector<int> chargeDistances;
    std::array<Robot, 4> robots;
    std::array<std::jthread, 4> workers;
    std::jthread consumer;
    std::unordered_set<std::uint64_t> ids;

    mutable std::shared_mutex snapshotGate;
    mutable std::mutex state;
    std::mutex controls;
    mutable std::mutex persistence;
    std::condition_variable stateChanged;
    std::atomic<bool> interrupted{true};
    bool started{}, running{}, paused{};
    Clock::time_point startedAt{}, activeSince{};
    Duration activeTime{};
    std::exception_ptr failure;
    std::string failureMessage;
    unsigned cycleMask{};
    int yielding{-1};
    int beneficiary{-1};
    std::uint64_t beneficiarySteps{};
    Duration yieldSince{};
    std::atomic<std::uint64_t> submitted{}, completed{}, rejected{}, moves{}, blockedMoves{},
        deadlocks{}, waitNs{}, lockWaitNs{};
};

} // namespace warehouse
