#include "textures.hpp"

#include <cstddef>
#include <system_error>

namespace warehouse::presentation {
namespace {

// Libera la Image al salir del ambito, incluso si hay errores.
struct ImageGuard {
    Image img{};
    ~ImageGuard() { if (img.data != nullptr) UnloadImage(img); }
};

bool isMagenta(Color c) {
    return c.r == 255 && c.g == 0 && c.b == 255;
}

} // namespace

SpriteAtlas::~SpriteAtlas() { unload(); }

std::vector<std::string> SpriteAtlas::load(const std::filesystem::path& assetsRoot) {
    std::vector<std::string> errors;
    if (loaded_) return errors;   // carga unica
    loaded_ = true;

    for (const SpriteSpec& spec : kSprites) {
        const auto idx = static_cast<std::size_t>(spec.id);
        const std::filesystem::path file = assetsRoot / std::filesystem::path(std::string(spec.relativePath));
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec)) {
            errors.push_back("falta el sprite " + file.string());
            continue;
        }
        ImageGuard guard;
        guard.img = LoadImage(file.string().c_str());
        if (guard.img.data == nullptr) {
            errors.push_back("raylib no pudo cargar " + file.string() +
                             " (requiere raylib compilado con SUPPORT_FILEFORMAT_BMP)");
            continue;
        }
        const int expectedH = spec.frameSize * spec.frames;
        if (guard.img.width != spec.frameSize || guard.img.height != expectedH) {
            errors.push_back(file.string() + ": dimensiones " + std::to_string(guard.img.width) + "x" +
                             std::to_string(guard.img.height) + ", se esperaba " +
                             std::to_string(spec.frameSize) + "x" + std::to_string(expectedH));
            continue;
        }
        // Conversion SOLO en memoria; el BMP en disco no se modifica.
        ImageFormat(&guard.img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        const Color background = GetImageColor(guard.img, 0, 0);
        if (isMagenta(background)) {
            ImageColorReplace(&guard.img, background, BLANK);
        }
        Texture2D tex = LoadTextureFromImage(guard.img);
        if (tex.id == 0) {
            errors.push_back("no se pudo crear la textura de " + file.string());
            continue;
        }
        SetTextureFilter(tex, TEXTURE_FILTER_POINT);
        textures_[idx] = tex;
        present_[idx] = true;
    }
    return errors;
}

void SpriteAtlas::unload() {
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        if (present_[i]) {
            UnloadTexture(textures_[i]);
            textures_[i] = Texture2D{};
            present_[i] = false;
        }
    }
    loaded_ = false;
}

bool SpriteAtlas::has(SpriteId id) const {
    return present_[static_cast<std::size_t>(id)];
}

bool SpriteAtlas::allRobotSprites() const {
    return has(SpriteId::BotBlue) && has(SpriteId::BotGreen) && has(SpriteId::BotRed) && has(SpriteId::BotViolet);
}

const Texture2D& SpriteAtlas::texture(SpriteId id) const {
    return textures_[static_cast<std::size_t>(id)];
}

Rectangle SpriteAtlas::frameRect(int frame, int frameSize) {
    const float s = static_cast<float>(frameSize);
    return Rectangle{0.0f, static_cast<float>(frame) * s, s, s};
}

} // namespace warehouse::presentation
