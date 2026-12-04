#include "app.hpp"

#include <iostream>
#include <optional>

#include <raylib.h>
#include <rlgl.h>

#include "renderer.hpp"
#include "textures.hpp"

namespace warehouse::presentation {
namespace {

std::optional<ui::Control> keyboardControl(Lifecycle l) {
    if (IsKeyPressed(KEY_SPACE)) {
        if (l == Lifecycle::Ready) return ui::Control::Start;
        if (l == Lifecycle::Running) return ui::Control::Pause;
        if (l == Lifecycle::Paused) return ui::Control::Resume;
    }
    if (IsKeyPressed(KEY_T)) return ui::Control::Stop;
    if (IsKeyPressed(KEY_R)) return ui::Control::Reset;
    if (IsKeyPressed(KEY_G)) return ui::Control::Save;
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_Q)) return ui::Control::Quit;
    return std::nullopt;
}

} // namespace

int runApp(SimulationSource& source, const AppOptions& opt) {
    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(ui::kWindowW, ui::kWindowH, opt.windowTitle.c_str());
    if (!IsWindowReady()) {
        std::cerr << "No se pudo abrir la ventana (sin display?)\n";
        return 3;
    }
    SetExitKey(KEY_NULL);   // Esc se maneja como control "Salir"
    SetTargetFPS(60);       // objetivo de render; no controla la simulacion

    int exitCode = 0;
    {
        // El atlas vive dentro de este bloque: se libera antes de CloseWindow.
        SpriteAtlas atlas;
        const std::vector<std::string> assetErrors = atlas.load(opt.assetsRoot);
        for (const auto& e : assetErrors) std::cerr << "assets: " << e << '\n';
        if (opt.requireAllSprites && !atlas.allRobotSprites()) exitCode = 4;

        std::string status = "Listo. Elija el modo y pulse Iniciar (Espacio).";
        bool showRoutes = true;
        bool quit = false;
        int frame = 0;
        Snapshot snap = source.snapshot();

        while (!quit && !WindowShouldClose()) {
            const Lifecycle lc = source.lifecycle();
            const auto buttons = ui::layoutControls(lc, snap.mode);
            const Vector2 mouse = GetMousePosition();
            const int mx = static_cast<int>(mouse.x), my = static_cast<int>(mouse.y);

            // Entrada: raton, teclado y guion automatico.
            std::vector<ui::Control> actions;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (auto c = ui::hitTest(buttons, mx, my)) actions.push_back(*c);
            }
            if (auto c = keyboardControl(lc)) actions.push_back(*c);
            if (IsKeyPressed(KEY_M) && lc == Lifecycle::Ready) {
                actions.push_back(snap.mode == SyncMode::Mutex ? ui::Control::ModeSpinlock : ui::Control::ModeMutex);
            }
            if (IsKeyPressed(KEY_V)) showRoutes = !showRoutes;
            for (const auto& a : opt.script) {
                if (a.frame == frame) actions.push_back(a.control);
            }
            for (const ui::Control c : actions) {
                try {
                    const ControlResult r = applyControl(source, c, opt.resultsDir);
                    status = r.status;
                    quit = quit || r.quit;
                } catch (const std::exception& error) {
                    status = std::string("Error del motor: ") + error.what();
                    std::cerr << status << '\n';
                    exitCode = 6;
                }
            }

            try {
                source.update();
            } catch (const std::exception& error) {
                status = std::string("Error del motor: ") + error.what();
                std::cerr << status << '\n';
                exitCode = 6;
            }
            snap = source.snapshot();
            const auto frameButtons = ui::layoutControls(source.lifecycle(), snap.mode);

            BeginDrawing();
            drawFrame(FrameView{snap, atlas, source.lifecycle(), source.capabilities(), source.label(), frameButtons,
                                status, assetErrors, showRoutes, ui::pixelToCell(snap.grid, mx, my),
                                ui::hitTest(frameButtons, mx, my)});
            ++frame;
            const bool last = opt.maxFrames > 0 && frame >= opt.maxFrames;
            if (last && !opt.screenshot.empty()) {
                rlDrawRenderBatchActive();   // vaciar el lote antes de leer el framebuffer
                Image shot = LoadImageFromScreen();
                if (!ExportImage(shot, opt.screenshot.string().c_str())) {
                    std::cerr << "No se pudo guardar la captura " << opt.screenshot << '\n';
                    exitCode = 5;
                }
                UnloadImage(shot);
            }
            EndDrawing();
            if (last) quit = true;
        }
        try {
            source.stop();
        } catch (const std::exception& error) {
            std::cerr << "Error del motor: " << error.what() << '\n';
            exitCode = 6;
        }
    }
    CloseWindow();
    return exitCode;
}

} // namespace warehouse::presentation
