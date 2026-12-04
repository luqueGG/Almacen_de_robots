// Propiedad RAII de las texturas de sprites. Debe crearse/cargarse DESPUES de
// InitWindow y destruirse ANTES de CloseWindow (el App lo garantiza por orden
// de declaracion). Solo se usa desde el hilo principal.
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include <raylib.h>

#include "asset_paths.hpp"

namespace warehouse::presentation {

class SpriteAtlas {
public:
    SpriteAtlas() = default;
    ~SpriteAtlas();
    SpriteAtlas(const SpriteAtlas&) = delete;
    SpriteAtlas& operator=(const SpriteAtlas&) = delete;

    // Carga todos los BMP una sola vez. Devuelve los errores (archivo ausente,
    // dimensiones inesperadas); los sprites que fallen quedan sin textura y el
    // renderer usa una primitiva de diagnostico.
    std::vector<std::string> load(const std::filesystem::path& assetsRoot);
    void unload();

    bool loaded() const { return loaded_; }
    bool has(SpriteId id) const;
    bool allRobotSprites() const;
    const Texture2D& texture(SpriteId id) const;   // precondicion: has(id)
    static Rectangle frameRect(int frame, int frameSize = 32);

private:
    std::array<Texture2D, kSpriteCount> textures_{};
    std::array<bool, kSpriteCount> present_{};
    bool loaded_{false};
};

} // namespace warehouse::presentation
