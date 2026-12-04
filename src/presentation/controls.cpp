// applyControl: traduce un control de la GUI a la API de SimulationSource.
// Sin Raylib, para poder probarlo sin entorno grafico.
#include <exception>

#include "app.hpp"
#include "warehouse/enum_names.hpp"

namespace warehouse::presentation {

ControlResult applyControl(SimulationSource& src, ui::Control c, const std::filesystem::path& resultsDir) {
    const Lifecycle l = src.lifecycle();
    if (!ui::controlEnabled(c, l)) {
        return {"Accion no disponible en estado " + std::string(ui::lifecycleLabel(l))};
    }
    switch (c) {
    case ui::Control::Start:
        src.start();
        return {"Simulacion iniciada"};
    case ui::Control::Pause:
        src.pause();
        return {"Simulacion en pausa"};
    case ui::Control::Resume:
        src.resume();
        return {"Simulacion reanudada"};
    case ui::Control::Stop:
        src.stop();
        return {"Simulacion detenida (puede guardar la exportacion final)"};
    case ui::Control::Reset:
        src.reset();
        return {"Reiniciado con la configuracion original"};
    case ui::Control::Save: {
        const bool partial = src.lifecycle() != Lifecycle::Stopped;
        try {
            src.saveResults(resultsDir);
        } catch (const std::exception& e) {
            return {std::string("Error al guardar: ") + e.what()};
        }
        return {"Guardado en " + resultsDir.string() +
                (partial ? "  (snapshot PARCIAL: detenga antes para la exportacion final)" : "  (exportacion final)")};
    }
    case ui::Control::ModeMutex:
    case ui::Control::ModeSpinlock: {
        const SyncMode m = c == ui::Control::ModeMutex ? SyncMode::Mutex : SyncMode::Spinlock;
        if (!src.selectMode(m)) return {"El modo no puede cambiarse con la simulacion activa"};
        return {"Modo seleccionado: " + std::string(syncModeName(m))};
    }
    case ui::Control::Quit:
        return {"Saliendo", true};
    }
    return {};
}

} // namespace warehouse::presentation
