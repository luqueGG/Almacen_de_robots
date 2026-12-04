#include <array>
#include <barrier>
#include <iostream>
#include <string_view>

#include "resources.hpp"
#include "warehouse/enum_names.hpp"

using namespace warehouse;
using namespace warehouse::concurrency;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto mode = syncModeFromName(std::string_view(argv[1]));
    if (!mode) return 2;
    constexpr int workersCount = 4;
    constexpr int operationsPerWorker = 100000;
    constexpr int operations = workersCount * operationsPerWorker;
    Inventory inventory({{"A", {}, operations}}, *mode);
    std::atomic<std::uint64_t> lockWait{};
    Clock::time_point start;
    std::barrier ready(workersCount + 1, [&]() noexcept { start = Clock::now(); });
    std::barrier finished(workersCount + 1);
    std::array<std::jthread, workersCount> workers;
    for (auto& worker : workers) {
        worker = std::jthread([&] {
            ready.arrive_and_wait();
            for (int count = 0; count < operationsPerWorker; ++count) inventory.take(0, lockWait);
            finished.arrive_and_wait();
        });
    }
    ready.arrive_and_wait();
    finished.arrive_and_wait();
    const auto total = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
    for (auto& worker : workers) worker.join();
    if (inventory.copy().front().stock != 0) return 1;
    std::cout << argv[1] << ',' << operations << ',' << total.count() << ',' << lockWait.load() << '\n';
}
