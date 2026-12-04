// Dibujo de un frame a partir de un Snapshot ya copiado. No conoce la fuente
// de snapshots (preview o motor real), no toma locks y no modifica estado.
// Solo se llama desde el hilo principal, entre BeginDrawing/EndDrawing.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "simulation_source.hpp"
#include "textures.hpp"
#include "ui_model.hpp"

namespace warehouse::presentation {

struct FrameView {
    const Snapshot& snapshot;
    const SpriteAtlas& atlas;
    Lifecycle lifecycle;
    SourceCapabilities capabilities;
    std::string_view sourceLabel;          // "PREVIEW" | "ENGINE"
    const std::vector<ui::Button>& buttons;
    std::string_view status;               // ultimo mensaje para el usuario
    const std::vector<std::string>& assetErrors;
    bool showRoutes;
    std::optional<Cell> hoveredCell;
    std::optional<ui::Control> hoveredButton;
};

void drawFrame(const FrameView& view);

} // namespace warehouse::presentation
