#include <algorithm>
#include <barrier>
#include <set>

#include "resources.hpp"
#include "test_support.hpp"

using namespace warehouse;
using namespace warehouse::concurrency;

TEST_CASE("cuatro hilos disputan la ultima unidad en ambos modos") {
    for (const auto mode : {SyncMode::Mutex, SyncMode::Spinlock}) {
        Inventory inventory({{"A", {}, 1}}, mode);
        std::barrier start(4);
        std::atomic<std::uint64_t> wait{};
        std::atomic<int> winners{};
        {
            std::array<std::jthread, 4> workers;
            for (auto& worker : workers) {
                worker = std::jthread([&] {
                    start.arrive_and_wait();
                    if (inventory.take(0, wait)) winners.fetch_add(1);
                });
            }
        }
        CHECK_EQ(winners.load(), 1);
        CHECK_EQ(inventory.copy().front().stock, 0);
    }
}

TEST_CASE("actualizacion perdida reproducible con atomicos y barrera") {
    std::atomic<int> counter{};
    std::barrier loaded(4);
    {
        std::array<std::jthread, 4> workers;
        for (auto& worker : workers) {
            worker = std::jthread([&] {
                const int before = counter.load(std::memory_order_relaxed);
                loaded.arrive_and_wait();
                counter.store(before + 1, std::memory_order_relaxed);
            });
        }
    }
    CHECK_EQ(counter.load(), 1);

    int protectedValue = 0;
    SpinLock lock;
    {
        std::array<std::jthread, 4> workers;
        for (auto& worker : workers) {
            worker = std::jthread([&] {
                counter.fetch_add(1, std::memory_order_relaxed);
                for (int iteration = 0; iteration < 1000; ++iteration) {
                    std::lock_guard guard(lock);
                    ++protectedValue;
                }
            });
        }
    }
    CHECK_EQ(counter.load(), 5);
    CHECK_EQ(protectedValue, 4000);
}

TEST_CASE("monitor FIFO notifica un pedido y despierta al cerrar") {
    OrderMonitor monitor;
    std::barrier started(2);
    std::optional<Order> first;
    std::jthread consumer([&] {
        started.arrive_and_wait();
        monitor.wait([] { return false; });
        first = monitor.pop();
    });
    started.arrive_and_wait();
    monitor.push({7, "A"});
    monitor.push({3, "B"});
    monitor.push({2, "B"});
    consumer.join();
    CHECK_EQ(first.value().id, 7U);
    CHECK_EQ(monitor.pop().value().id, 3U);
    CHECK_EQ(monitor.pop().value().id, 2U);
    CHECK(!monitor.pop());
    std::barrier closing(2);
    std::jthread idle([&] {
        closing.arrive_and_wait();
        monitor.wait([] { return false; });
    });
    closing.arrive_and_wait();
    monitor.close();
    idle.join();
}

TEST_CASE("semaforo limita a dos permisos simultaneos y los devuelve por RAII") {
    StationSemaphore pool(2);
    std::barrier attempted(4);
    std::barrier observed(4);
    std::atomic<int> holders{};
    std::atomic<int> maxObserved{};
    {
        std::array<std::jthread, 4> workers;
        for (auto& worker : workers) {
            worker = std::jthread([&] {
                Permit permit(pool);
                if (permit) holders.fetch_add(1);
                attempted.arrive_and_wait();
                maxObserved.store(holders.load());
                observed.arrive_and_wait();
            });
        }
    }
    // try_acquire admite falsos negativos. Al menos estas adquisiciones
    // bloqueantes confirman que cada permiso vuelve exactamente una vez.
    CHECK(maxObserved.load() <= 2);
    pool.acquire();
    pool.acquire();
    CHECK(!pool.try_acquire());
    pool.release(2);
}

TEST_CASE("cuatro productores, consumidor y cierre sin perdida ni duplicados") {
    Messages queue;
    std::jthread consumer([&] { queue.consume(); });
    const auto start = Clock::now();
    constexpr int batch = 100;
    {
        std::array<std::jthread, 4> workers;
        for (int id = 0; id < 4; ++id) {
            workers[static_cast<std::size_t>(id)] = std::jthread([&, id] {
                for (int item = 0; item < batch; ++item) {
                    queue.post(start, id, static_cast<std::uint64_t>(id * batch + item), "test", {});
                }
            });
        }
    }
    queue.close();
    consumer.join();
    const auto events = queue.copy();
    CHECK_EQ(events.size(), 400U);
    std::set<std::uint64_t> orders;
    for (std::size_t index = 0; index < events.size(); ++index) {
        CHECK_EQ(events[index].sequence, index + 1);
        CHECK(orders.insert(events[index].order).second);
        if (index != 0) CHECK(events[index].timeNs >= events[index - 1].timeNs);
    }
}

TEST_MAIN()
