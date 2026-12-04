// Declaracion del motor concurrente. FASE 1 SOLO DECLARA: la implementacion
// (src/concurrency/) y loadConfig pertenecen a la fase 2. Ningun target de la
// fase 1 enlaza simbolos de Engine.
#pragma once

#include <filesystem>
#include <memory>

#include "warehouse/contracts.hpp"

namespace warehouse {

class Engine {
public:
    explicit Engine(Config config);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    void start();
    void pause();
    void resume();
    void stop();
    bool submit(Order order);
    Snapshot snapshot() const;
    void saveResults(const std::filesystem::path& directory) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

Config loadConfig(const std::filesystem::path& file);

} // namespace warehouse
