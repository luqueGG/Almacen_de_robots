// Bucle principal de la GUI (hilo principal): entrada -> source.update() ->
// un snapshot por frame -> drawFrame. Generico sobre SimulationSource, de modo
// que warehouse_preview (fase 1) y warehouse_gui (fase 2) comparten este codigo.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "simulation_source.hpp"
#include "ui_model.hpp"

namespace warehouse::presentation {

struct ScriptedAction {
    int frame;            // frame en el que se ejecuta (0 = primero)
    ui::Control control;
};

struct AppOptions {
    std::filesystem::path assetsRoot;            // directorio que contiene bitsnbots/
    std::filesystem::path resultsDir{"results/preview"};
    std::string windowTitle{"Almacen de robots"};
    int maxFrames{0};                            // 0 = hasta cerrar la ventana
    std::filesystem::path screenshot;            // si no vacio, captura al ultimo frame
    std::vector<ScriptedAction> script;          // acciones automaticas (pruebas/demo)
    bool requireAllSprites{false};               // fallar si falta algun BMP de robot
};

// Devuelve el codigo de salida del proceso (0 = correcto).
int runApp(SimulationSource& source, const AppOptions& options);

// Ejecuta un control sobre la fuente y devuelve el mensaje de estado. Sin
// Raylib: tambien lo usan las pruebas de ciclo de vida.
struct ControlResult {
    std::string status;
    bool quit{false};
};
ControlResult applyControl(SimulationSource& source, ui::Control control, const std::filesystem::path& resultsDir);

} // namespace warehouse::presentation
