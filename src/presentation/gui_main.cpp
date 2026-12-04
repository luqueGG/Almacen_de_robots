// Entrada de warehouse_gui. runApp comparte el renderer y los controles.
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>

#include "app.hpp"
#include "asset_paths.hpp"
#include "engine_source.hpp"

namespace fs = std::filesystem;
using namespace warehouse;
using namespace warehouse::presentation;

namespace {

fs::path executableDir(const char* argv0) {
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);   // Linux
    if (!ec) return self.parent_path();
    const fs::path p = fs::absolute(argv0, ec);
    return ec ? fs::current_path() : p.parent_path();
}

std::optional<fs::path> firstExisting(std::initializer_list<fs::path> candidates) {
    std::error_code ec;
    for (const auto& c : candidates) {
        if (fs::exists(c, ec)) return c;
    }
    return std::nullopt;
}

std::optional<ui::Control> controlFromName(const std::string& n) {
    if (n == "start") return ui::Control::Start;
    if (n == "pause") return ui::Control::Pause;
    if (n == "resume") return ui::Control::Resume;
    if (n == "stop") return ui::Control::Stop;
    if (n == "reset") return ui::Control::Reset;
    if (n == "save") return ui::Control::Save;
    if (n == "quit") return ui::Control::Quit;
    if (n == "mutex") return ui::Control::ModeMutex;
    if (n == "spinlock") return ui::Control::ModeSpinlock;
    return std::nullopt;
}

bool parseScript(const std::string& text, std::vector<ScriptedAction>& out) {
    std::stringstream ss(text);
    std::string item;
    while (std::getline(ss, item, ',')) {
        const auto at = item.find('@');
        if (at == std::string::npos) return false;
        const auto c = controlFromName(item.substr(0, at));
        if (!c) return false;
        int frame{};
        const auto first = item.data() + at + 1;
        const auto last = item.data() + item.size();
        const auto [end, error] = std::from_chars(first, last, frame);
        if (error != std::errc{} || end != last || frame < 0) return false;
        out.push_back({frame, *c});
    }
    return !out.empty();
}

void usage() {
    std::cerr << "uso: warehouse_gui [--config FILE] [--assets DIR] [--out DIR] [--frames N]\n"
                 "                         [--screenshot FILE.png] [--script ctrl@frame,...] [--require-sprites]\n"
                 "  ctrl: start pause resume stop reset save quit mutex spinlock\n";
}

} // namespace

int main(int argc, char** argv) {
    const fs::path exeDir = executableDir(argv[0]);
    std::optional<fs::path> config;
    std::optional<fs::path> assets;
    AppOptions opt;
    opt.resultsDir = "results/gui";

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) { usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--config") config = next();
        else if (a == "--assets") assets = next();
        else if (a == "--out") opt.resultsDir = next();
        else if (a == "--frames") {
            const auto value = next();
            const auto last = value.data() + value.size();
            const auto [end, error] = std::from_chars(value.data(), last, opt.maxFrames);
            if (error != std::errc{} || end != last || opt.maxFrames <= 0) {
                std::cerr << "--frames debe ser un entero positivo\n";
                return 2;
            }
        }
        else if (a == "--screenshot") opt.screenshot = next();
        else if (a == "--require-sprites") opt.requireAllSprites = true;
        else if (a == "--script") {
            if (!parseScript(next(), opt.script)) { std::cerr << "--script invalido\n"; return 2; }
        } else if (a == "--help" || a == "-h") { usage(); return 0; }
        else { std::cerr << "argumento desconocido: " << a << '\n'; usage(); return 2; }
    }

    // Configuracion: --config o data/warehouse.json (directorio actual o junto al ejecutable).
    if (!config) {
        config = firstExisting({fs::path("data/warehouse.json"), exeDir / "data/warehouse.json"});
        if (!config) { std::cerr << "No se encontro data/warehouse.json (use --config)\n"; return 2; }
    }
    // Assets: --assets o assets/ (directorio actual, junto al ejecutable o arbol fuente).
    const fs::path probe = fs::path(std::string(spriteSpec(SpriteId::BotBlue).relativePath));
    if (!assets) {
        for (const fs::path& c : {fs::path("assets"), exeDir / "assets", exeDir / ".." / "assets"}) {
            std::error_code ec;
            if (fs::exists(c / probe, ec)) { assets = c; break; }
        }
        if (!assets) assets = fs::path("assets");   // se informara el error al cargar
    }
    opt.assetsRoot = *assets;

    try {
        EngineSource source(loadConfig(*config));
        return runApp(source, opt);
    } catch (const std::exception& error) {
        std::cerr << "warehouse_gui: " << error.what() << '\n';
        return 2;
    }
}
