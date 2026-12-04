#include <algorithm>
#include <charconv>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>

#include "warehouse/engine.hpp"
#include "warehouse/enum_names.hpp"

namespace {

using namespace std::chrono_literals;

constexpr auto usage =
    "uso: warehouse_cli --config FILE [--mode mutex|spinlock] --duration-ms N --out DIR";

int durationFrom(std::string_view value) {
    int duration{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), duration);
    if (error != std::errc{} || end != value.data() + value.size() || duration <= 0) {
        throw std::invalid_argument("--duration-ms debe ser un entero positivo");
    }
    return duration;
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::filesystem::path input = "data/warehouse.json", output = "results/run";
        std::optional<warehouse::SyncMode> mode;
        int duration{};
        for (int index = 1; index < argc; ++index) {
            const std::string_view option = argv[index];
            if (option == "--help" || option == "-h") {
                std::cout << usage << '\n';
                return 0;
            }
            if (++index == argc) throw std::invalid_argument("falta el valor de " + std::string(option));
            const std::string_view value = argv[index];
            if (option == "--config") input = value;
            else if (option == "--out") output = value;
            else if (option == "--duration-ms") duration = durationFrom(value);
            else if (option == "--mode") {
                mode = warehouse::syncModeFromName(value);
                if (!mode) throw std::invalid_argument("--mode debe ser mutex o spinlock");
            } else {
                throw std::invalid_argument("argumento desconocido: " + std::string(option));
            }
        }
        if (duration == 0) throw std::invalid_argument("falta --duration-ms");

        auto config = warehouse::loadConfig(input);
        if (mode) config.mode = *mode;
        warehouse::Engine engine(std::move(config));
        engine.start();
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + std::chrono::milliseconds(duration);
        while (Clock::now() < deadline && engine.snapshot().running) {
            std::this_thread::sleep_until(std::min(deadline, Clock::now() + 25ms));
        }
        std::exception_ptr failure;
        try { engine.stop(); }
        catch (...) { failure = std::current_exception(); }
        engine.saveResults(output);
        if (failure) std::rethrow_exception(failure);
        const auto result = engine.snapshot();
        std::cout << result.metrics.completed << " completados, " << result.metrics.rejected
                  << " rechazados, " << result.metrics.pending << " pendientes, "
                  << result.metrics.inFlight << " en curso. Resultados en " << output << '\n';
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << '\n' << usage << '\n';
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "warehouse_cli: " << error.what() << '\n';
        return 1;
    }
}
