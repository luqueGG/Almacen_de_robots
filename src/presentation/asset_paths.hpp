// Rutas de los sprites originales de Bits & Bots, relativas al directorio
// `assets/` (que CMake copia junto al ejecutable). Sin Raylib: las pruebas sin
// GUI verifican que existan y tengan las dimensiones esperadas.
#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace warehouse::presentation {

enum class SpriteId { BotBlue, BotGreen, BotRed, BotViolet, GoalBlue, GoalGreen };
inline constexpr int kSpriteCount = 6;

struct SpriteSpec {
    SpriteId id;
    std::string_view relativePath;   // relativo a assets/
    int frameSize;                   // lado de cada fotograma (px)
    int frames;                      // fotogramas apilados verticalmente
};

// Hojas verticales: rectangulo de origen del fotograma f = (0, f*32, 32, 32).
// Inspeccion visual de botXxx.32x32.bmp (12 fotogramas):
//   0-3  vista frontal (pequena animacion de ojos/antena)
//   4-7  vista trasera
//   8-11 silueta de color que se desvanece (teletransporte)
// No hay fotogramas laterales; el MVP usa el fotograma 0 estatico.
// goalXxx.32x32.bmp: 4 fotogramas de una plataforma (32x128).
inline constexpr std::array<SpriteSpec, kSpriteCount> kSprites{{
    {SpriteId::BotBlue, "bitsnbots/resource/images/botBlue.32x32.bmp", 32, 12},
    {SpriteId::BotGreen, "bitsnbots/resource/images/botGreen.32x32.bmp", 32, 12},
    {SpriteId::BotRed, "bitsnbots/resource/images/botRed.32x32.bmp", 32, 12},
    {SpriteId::BotViolet, "bitsnbots/resource/images/botViolet.32x32.bmp", 32, 12},
    {SpriteId::GoalBlue, "bitsnbots/resource/images/goalBlue.32x32.bmp", 32, 4},
    {SpriteId::GoalGreen, "bitsnbots/resource/images/goalGreen.32x32.bmp", 32, 4},
}};

inline constexpr int kRobotFrame = 0;   // fotograma estatico frontal

// Robot ID 0..3 -> azul, verde, rojo, violeta (contrato).
constexpr SpriteId robotSprite(int robotId) {
    switch (robotId) {
    case 0: return SpriteId::BotBlue;
    case 1: return SpriteId::BotGreen;
    case 2: return SpriteId::BotRed;
    default: return SpriteId::BotViolet;
    }
}

constexpr const SpriteSpec& spriteSpec(SpriteId id) {
    return kSprites[static_cast<std::size_t>(id)];
}

} // namespace warehouse::presentation
