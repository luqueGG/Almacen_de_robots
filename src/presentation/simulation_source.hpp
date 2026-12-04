// Interfaz de presentacion: lo UNICO que el renderer/App conoce de la
// simulacion. Sin Raylib. Todas las llamadas se hacen desde el hilo principal
// de la GUI.
//
//  - Fase 1: PreviewSource (preview_source.hpp) implementa una demostracion
//    local, determinista y estrictamente secuencial (etiqueta "PREVIEW").
//  - Fase 2: un EngineSource implementara esta misma interfaz sobre
//    warehouse::Engine (engine.hpp) sin modificar renderer.cpp ni app.cpp.
//    Ver docs/handoff.md, seccion "Puntos de conexion de la GUI".
#pragma once

#include <filesystem>
#include <string_view>

#include "warehouse/contracts.hpp"

namespace warehouse::presentation {

// Ciclo de vida visible por la GUI. Una instancia arranca una sola vez
// (Ready -> Running <-> Paused -> Stopped); reset() vuelve a Ready con la
// configuracion original.
enum class Lifecycle { Ready, Running, Paused, Stopped };

// Que metricas del Snapshot son reales para esta fuente. Lo que no lo sea se
// muestra como "N/D" en el panel en lugar de un cero enganoso.
struct SourceCapabilities {
    bool timingMetrics{false};     // waitNs, lockWaitNs medidos de verdad
    bool deadlockMetrics{false};   // deadlocks (ciclos de espera) detectados de verdad
    bool realElapsed{false};       // elapsedMs es tiempo monotonico real (no simulado)
};

class SimulationSource {
public:
    virtual ~SimulationSource() = default;

    // Copia consistente por valor; la GUI llama una vez por frame y renderiza
    // sin locks a partir de esta copia.
    virtual Snapshot snapshot() const = 0;

    virtual void start() = 0;     // solo desde Ready
    virtual void pause() = 0;     // solo desde Running
    virtual void resume() = 0;    // solo desde Paused
    virtual void stop() = 0;      // idempotente; Running/Paused -> Stopped
    virtual void reset() = 0;     // stop + nueva instancia con la configuracion original

    // Escribe resultados en `directory` (lo crea si falta). Si la fuente no
    // esta detenida, el resultado es un snapshot PARCIAL y asi se indica.
    // Lanza std::exception con mensaje si falla la escritura.
    virtual void saveResults(const std::filesystem::path& directory) const = 0;

    // Modo de sincronizacion para la PROXIMA ejecucion; solo en Ready.
    // Devuelve false (sin cambiar nada) si la simulacion ya esta activa.
    virtual bool selectMode(SyncMode mode) = 0;

    // Llamada una vez por frame desde el hilo de la GUI. La preview avanza aqui
    // su demostracion secuencial; una fuente con hilos propios la deja vacia.
    virtual void update() {}

    virtual Lifecycle lifecycle() const = 0;
    virtual SourceCapabilities capabilities() const = 0;
    virtual std::string_view label() const = 0;   // "PREVIEW" | "ENGINE"
};

} // namespace warehouse::presentation
