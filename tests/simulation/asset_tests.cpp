// Verifica los BMP originales sin Raylib: existencia, firma, dimensiones,
// profundidad de color (32 bpp), fondo magenta y que los cuatro robots sean distintos.
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "asset_paths.hpp"
#include "test_support.hpp"

#ifndef WAREHOUSE_SOURCE_DIR
#error "WAREHOUSE_SOURCE_DIR debe definirse desde CMake"
#endif

using namespace warehouse::presentation;

namespace {

std::vector<unsigned char> readAll(const std::string& rel) {
    const std::string path = std::string(WAREHOUSE_SOURCE_DIR) + "/assets/" + rel;
    std::ifstream in(path, std::ios::binary);
    if (!in) throw testing::Failure("no existe " + path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::int32_t le32(const std::vector<unsigned char>& b, std::size_t off) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(b[off]) | (static_cast<std::uint32_t>(b[off + 1]) << 8) |
                                     (static_cast<std::uint32_t>(b[off + 2]) << 16) | (static_cast<std::uint32_t>(b[off + 3]) << 24));
}

std::uint16_t le16(const std::vector<unsigned char>& b, std::size_t off) {
    return static_cast<std::uint16_t>(b[off] | (b[off + 1] << 8));
}

} // namespace

TEST_CASE("los sprites usados existen con firma BMP y dimensiones esperadas") {
    for (const SpriteSpec& s : kSprites) {
        const auto b = readAll(std::string(s.relativePath));
        CHECK(b.size() > 54);
        CHECK(b[0] == 'B' && b[1] == 'M');
        CHECK_EQ(le32(b, 18), s.frameSize);
        const std::int32_t h = le32(b, 22);
        CHECK_EQ(h < 0 ? -h : h, s.frameSize * s.frames);
        CHECK_EQ(le16(b, 28), std::uint16_t{32});   // 32 bpp (BGRX), BI_RGB
        CHECK_EQ(le32(b, 30), 0);
    }
}

TEST_CASE("hojas de robot de 32x384 con fondo magenta") {
    for (int id = 0; id < 4; ++id) {
        const auto& spec = spriteSpec(robotSprite(id));
        CHECK_EQ(spec.frames, 12);
        const auto b = readAll(std::string(spec.relativePath));
        const auto off = static_cast<std::size_t>(le32(b, 10));
        // Primer pixel almacenado (BGRX): magenta 255,0,255.
        CHECK(b[off] == 255 && b[off + 1] == 0 && b[off + 2] == 255);
    }
}

TEST_CASE("cuatro colores distintos: R1 azul, R2 verde, R3 rojo, R4 violeta") {
    CHECK(robotSprite(0) == SpriteId::BotBlue);
    CHECK(robotSprite(1) == SpriteId::BotGreen);
    CHECK(robotSprite(2) == SpriteId::BotRed);
    CHECK(robotSprite(3) == SpriteId::BotViolet);
    std::vector<std::vector<unsigned char>> files;
    for (int id = 0; id < 4; ++id) files.push_back(readAll(std::string(spriteSpec(robotSprite(id)).relativePath)));
    for (std::size_t i = 0; i < files.size(); ++i)
        for (std::size_t j = i + 1; j < files.size(); ++j) CHECK(files[i] != files[j]);
}

TEST_MAIN()
