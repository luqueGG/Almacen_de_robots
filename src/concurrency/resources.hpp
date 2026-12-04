#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <list>
#include <mutex>
#include <optional>
#include <semaphore>
#include <thread>
#include <utility>
#include <vector>

#include "warehouse/contracts.hpp"

namespace warehouse::concurrency {

using Clock = std::chrono::steady_clock;

class SpinLock {
public:
    void lock() noexcept {
        while (flag_.test_and_set(std::memory_order_acquire)) {
            while (flag_.test(std::memory_order_relaxed)) std::this_thread::yield();
        }
    }
    void unlock() noexcept { flag_.clear(std::memory_order_release); }

private:
    std::atomic_flag flag_{};
};

class Inventory {
public:
    Inventory(std::vector<Product> products, SyncMode mode)
        : products_(std::move(products)), mode_(mode) {}

    bool take(std::size_t index, std::atomic<std::uint64_t>& waitNs) {
        const auto acquireAndTake = [&](auto& mutex) {
            const auto begin = Clock::now();
            std::unique_lock lock(mutex);
            const auto waited = Clock::now() - begin;
            auto& stock = products_[index].stock;
            const bool available = stock > 0;
            if (available) --stock;
            lock.unlock();
            waitNs.fetch_add(static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(waited).count()),
                std::memory_order_relaxed);
            return available;
        };
        if (mode_ == SyncMode::Mutex) return acquireAndTake(mutex_);
        return acquireAndTake(spin_);
    }

    // Caller holds the engine's exclusive snapshot lock.
    std::vector<Product> copy() const { return products_; }

private:
    std::vector<Product> products_;
    SyncMode mode_;
    std::mutex mutex_;
    SpinLock spin_;
};

class OrderMonitor {
public:
    void initialize(const std::vector<Order>& orders) {
        std::lock_guard lock(mutex_);
        queue_.assign(orders.begin(), orders.end());
    }
    void push(Order order) {
        {
            std::lock_guard lock(mutex_);
            queue_.push_back(std::move(order));
        }
        cv_.notify_one();
    }
    std::optional<Order> pop() {
        std::lock_guard lock(mutex_);
        if (queue_.empty()) return std::nullopt;
        auto order = std::move(queue_.front());
        queue_.pop_front();
        return order;
    }
    template<class Interrupted>
    void wait(Interrupted interrupted) {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [&] { return closed_ || !queue_.empty() || interrupted(); });
    }
    void wake() {
        // Serialize with predicate evaluation before notifying.
        std::lock_guard lock(mutex_);
        cv_.notify_all();
    }
    void close() {
        std::lock_guard lock(mutex_);
        closed_ = true;
        cv_.notify_all();
    }
    std::size_t size() const {
        std::lock_guard lock(mutex_);
        return queue_.size();
    }
    std::vector<Order> copy() const {
        std::lock_guard lock(mutex_);
        return {queue_.begin(), queue_.end()};
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Order> queue_;
    bool closed_{};
};

using StationSemaphore = std::counting_semaphore<2>;
class Permit {
public:
    explicit Permit(StationSemaphore& pool) : pool_(pool.try_acquire() ? &pool : nullptr) {}
    Permit(Permit&& other) noexcept : pool_(std::exchange(other.pool_, nullptr)) {}
    ~Permit() { if (pool_) pool_->release(); }
    explicit operator bool() const { return pool_ != nullptr; }

private:
    StationSemaphore* pool_;
};

struct Event {
    std::uint64_t sequence;
    std::uint64_t timeNs;
    int robot;
    std::uint64_t order;
    std::string_view type;
    std::string detail;
};

class Messages {
public:
    void post(Clock::time_point start, int robot, std::uint64_t order,
              std::string_view type, std::string detail) {
        std::lock_guard lock(mutex_);
        const auto time = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
        pending_.push_back({sequence_, static_cast<std::uint64_t>(time.count()), robot,
                            order, type, std::move(detail)});
        ++sequence_;
        cv_.notify_one();
    }
    void consume() {
        std::unique_lock lock(mutex_);
        for (;;) {
            cv_.wait(lock, [&] { return closed_ || !pending_.empty(); });
            if (pending_.empty()) return;
            // Moving a node keeps snapshots coherent even while the consumer drains.
            archive_.splice(archive_.end(), pending_, pending_.begin());
            lock.unlock();
            lock.lock();
        }
    }
    void close() {
        std::lock_guard lock(mutex_);
        closed_ = true;
        cv_.notify_all();
    }
    std::vector<Event> copy() const {
        std::lock_guard lock(mutex_);
        std::vector<Event> result(archive_.begin(), archive_.end());
        result.insert(result.end(), pending_.begin(), pending_.end());
        return result;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::list<Event> pending_, archive_;
    std::uint64_t sequence_{1};
    bool closed_{};
};

} // namespace warehouse::concurrency
