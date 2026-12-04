# Handoff fase 1 → fase 2

Integrante 1 (simulación, navegación y presentación). Este documento es la entrada obligatoria
de la fase 2 junto con la rama/PR de fase 1.

## 1. Identificación de la entrega

| Dato | Valor |
|---|---|
| Repositorio | https://github.com/luqueGG/Almacen_de_robots |
| Rama | `feature/simulation` (creada desde `main` @ `1307debfc8ddeb09fffa100b323ccf938f54a307`) |
| **Último commit de código de fase 1** | `419d13c357acfe8c95e085346d7baa300c2daedb` |
| Commits posteriores | solo documentación (`README.md`, `docs/`); no cambian código ni pruebas |
| SHA de `main` con la entrega | **pendiente**: se conoce al hacer merge del PR. Verificar con `git log --oneline main` que contiene `419d13c` (o el commit de merge que lo incluye). |

Historial de fase 1 (más antiguo primero):

```
dde3ad3 chore: bootstrap shared warehouse contracts and build
37e3822 feat: implement grid navigation and robot planning helpers
1562fbc test: cover grid and deterministic A star routing
8edde7c feat: add reusable warehouse config loader and validation
b2c7800 feat: import original BMP assets and texture loader
e2bdcf0 feat: render warehouse robots and simulation controls
6893e25 fix: resolve head-on livelock in preview demo scenario
a5cc915 test: validate preview rendering and lifecycle
419d13c fix: place every sample pickup next to a shelf
```

## 2. Entorno de verificación

WSL2 Ubuntu 24.04 · GCC 13.3.0 · CMake 3.28.3 · GNU Make · Raylib 5.5 (tarball fijado, con
`SUPPORT_FILEFORMAT_BMP`) · nlohmann/json 3.11.3 (tarball fijado) · display WSLg, OpenGL 4.5
Mesa llvmpipe. No se verificó en Windows nativo ni macOS.

## 3. Comandos y resultados reales

Ejecutados sobre un **clon limpio** en el commit `419d13c`:

```bash
cmake -S . -B build -DWAREHOUSE_GUI=OFF -DBUILD_TESTING=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```
```
1/6 contracts_tests ... Passed   2/6 geometry_tests ... Passed   3/6 robot_logic_tests ... Passed
4/6 config_tests ...... Passed   5/6 asset_tests ...... Passed   6/6 preview_tests ....... Passed
100% tests passed, 0 tests failed out of 6
```

```bash
cmake -S . -B build-gui -DWAREHOUSE_GUI=ON -DBUILD_TESTING=ON -DWAREHOUSE_GUI_TESTS=ON
cmake --build build-gui -j
ctest --test-dir build-gui --output-on-failure
```
```
1–6 (las mismas) ... Passed
7/8 preview_gui_smoke ..... Passed  5.47 sec   (abre la ventana, guion start/pause/resume/stop/
8/8 preview_gui_outputs ... Passed             save/reset/spinlock/start, exige los 4 BMP, captura)
100% tests passed, 0 tests failed out of 8
```

Sanitizers (builds separados, `-DCMAKE_BUILD_TYPE=Debug -DWAREHOUSE_GUI=OFF`):

| Build | Opción | Resultado |
|---|---|---|
| ASan + UBSan | `-DWAREHOUSE_SANITIZE=address` | 6/6 pruebas, sin informes |
| TSan | `-DWAREHOUSE_SANITIZE=thread` | 6/6 pruebas, sin informes (fase 1 no crea hilos; TSan será relevante en fase 2) |

Advertencias: el código propio compila sin warnings con `-Wall -Wextra -Wpedantic -Wconversion
-Wshadow`. Solo aparecen `-Wunused-result` dentro del código de terceros de Raylib
(`rcore.c`, `miniaudio.h`, `jar_mod.h`).

`warehouse_preview` no contiene símbolos de `warehouse::Engine` (`nm -C ... | grep -c
warehouse::Engine` → 0).

Ejecución completa de la demo (`--script start@1,stop@3650,save@3660`): 410 pasos, 16 pedidos,
14 completados, 2 rechazados, 0 pendientes, 0 en curso, 572 movimientos, 29 bloqueados.
Son datos de la **demostración secuencial**, no resultados experimentales.

## 4. Árbol de archivos de fase 1

```
.gitattributes  .gitignore  CMakeLists.txt  LICENSE  README.md
cmake/Dependencies.cmake            versiones y SHA-256 fijados (json 3.11.3, raylib 5.5)
data/warehouse.json                 mapa 20x16, 4 starts, 2 Charge, 2 Delivery, 6 Pickup, 16 pedidos
assets/CREDITS.md
assets/bitsnbots/resource/images/*.bmp   (16 BMP originales, sin modificar)
assets/bitsnbots/resource/tiles/sampleTiles.64x64.bmp
include/warehouse/contracts.hpp     contrato exacto (Cell, Tile, RobotState, SyncMode, Grid, ...)
include/warehouse/geometry.hpp      validGrid, inBounds, walkable, manhattan, findPath
include/warehouse/robot_logic.hpp   chooseTarget, batteryAfterMove
include/warehouse/engine.hpp        Engine y loadConfig: SOLO declaraciones (fase 2 implementa)
include/warehouse/config_io.hpp     ConfigError, validateConfig, parseConfigJson, readConfigFile
include/warehouse/enum_names.hpp    tileName/tileFromName, robotStateName, syncModeName/FromName
src/simulation/{geometry,robot_logic,config_io,enum_names}.cpp
src/presentation/simulation_source.hpp   INTERFAZ de presentación (punto de conexión)
src/presentation/ui_model.{hpp,cpp}      layout, botones, panel, formatos (sin Raylib)
src/presentation/app.hpp, controls.cpp   AppOptions, runApp, applyControl (sin Raylib)
src/presentation/app.cpp                 bucle Raylib genérico sobre SimulationSource
src/presentation/renderer.{hpp,cpp}      drawFrame(FrameView)
src/presentation/textures.{hpp,cpp}      SpriteAtlas (carga BMP RAII)
src/presentation/asset_paths.hpp         rutas y fotogramas de sprites
src/presentation/preview_scenario.{hpp,cpp}  demostración secuencial (fixture)
src/presentation/preview_source.{hpp,cpp}    adaptador de demostración (PREVIEW)
src/presentation/preview_main.cpp        main de warehouse_preview
tests/simulation/CMakeLists.txt + {contracts,geometry,robot_logic,config,asset,preview}_tests.cpp
tests/simulation/{test_support,grid_fixtures}.hpp
docs/simulation.md  docs/handoff.md  docs/img/preview_{running,final}.png
```

## 5. Targets y opciones de CMake

| Target | Depende de | Notas |
|---|---|---|
| `warehouse_logic` | — | contratos + geometry + robot_logic + enum_names. Sin Raylib, sin hilos |
| `warehouse_config` | logic, nlohmann_json (privado) | cargador/validador reutilizable |
| `warehouse_ui_model` | logic | interfaz `SimulationSource`, modelo de UI, `applyControl` |
| `warehouse_preview_source` | ui_model | demostración. **Fase 2: fuera del producto, solo fixture** |
| `warehouse_renderer` | ui_model, raylib | texturas, renderer, `runApp` (reutilizar en `warehouse_gui`) |
| `warehouse_preview` | renderer, preview_source, config | ejecutable de fase 1 |

Opciones: `WAREHOUSE_GUI` (ON), `WAREHOUSE_GUI_TESTS` (OFF), `WAREHOUSE_SANITIZE`
(`""|address|thread`), `WAREHOUSE_USE_SYSTEM_RAYLIB` (OFF). `warehouse_options` es una librería
INTERFACE con los warnings y sanitizers: enlazarla en los targets nuevos.

Compilar sin Raylib: `-DWAREHOUSE_GUI=OFF` (no se descarga ni se busca Raylib). Sin red: ver
README, "Dependencias y compilación sin red" (`FETCHCONTENT_SOURCE_DIR_*` o paquetes del sistema).

## 6. Puntos de conexión de la GUI (firmas reales)

`src/presentation/simulation_source.hpp`, namespace `warehouse::presentation`:

```cpp
enum class Lifecycle { Ready, Running, Paused, Stopped };
struct SourceCapabilities { bool timingMetrics{false}; bool deadlockMetrics{false}; bool realElapsed{false}; };

class SimulationSource {
public:
    virtual ~SimulationSource() = default;
    virtual Snapshot snapshot() const = 0;
    virtual void start() = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;
    virtual void stop() = 0;
    virtual void reset() = 0;
    virtual void saveResults(const std::filesystem::path& directory) const = 0;
    virtual bool selectMode(SyncMode mode) = 0;
    virtual void update() {}
    virtual Lifecycle lifecycle() const = 0;
    virtual SourceCapabilities capabilities() const = 0;
    virtual std::string_view label() const = 0;
};
```

`src/presentation/app.hpp`:

```cpp
struct AppOptions { std::filesystem::path assetsRoot; std::filesystem::path resultsDir{"results/preview"};
                    std::string windowTitle; int maxFrames{0}; std::filesystem::path screenshot;
                    std::vector<ScriptedAction> script; bool requireAllSprites{false}; };
int runApp(SimulationSource& source, const AppOptions& options);
ControlResult applyControl(SimulationSource& source, ui::Control control, const std::filesystem::path& resultsDir);
```

**Contrato que asume la GUI** (todo desde el hilo principal):

- `snapshot()` se llama una vez por frame (60 FPS objetivo) y debe devolver una copia consistente
  y rápida. `Snapshot::running` = activa (también en pausa); `paused` = en pausa.
- `start()` solo en `Ready`; `pause()` en `Running`; `resume()` en `Paused`; `stop()` idempotente.
  La GUI ya deshabilita los controles no válidos (`ui::controlEnabled`), pero el adaptador debe
  tolerar llamadas repetidas.
- `pause()`/`stop()` se ejecutan en el hilo de la GUI: deben retornar en tiempo acotado (puntos
  seguros del motor). `runApp` llama `stop()` antes de cerrar la ventana.
- `reset()`: **stop → destruir `Engine` → `std::make_unique<Engine>(configOriginal)`** con el modo
  seleccionado, y volver a `Ready`.
- `selectMode()`: solo en `Ready`; guarda el modo para la próxima instancia (`Config::mode`). Nunca
  cambia un motor activo.
- `saveResults()` puede lanzar; `applyControl` muestra el error. Si no está `Stopped`, la GUI
  avisa que es un snapshot parcial.
- `update()`: el motor real usa sus propios hilos → dejarlo vacío.
- `capabilities()`: con el motor real devolver `{true, true, true}` para que el panel muestre
  `deadlocks`, `waitNs`, `lockWaitNs` y "Tiempo ejecución" en lugar de N/D.
- `label()`: `"ENGINE"` (oculta la franja PREVIEW).

### Esqueleto sugerido para fase 2 (no implementado aquí)

```cpp
// src/presentation/engine_source.{hpp,cpp}  — adaptador hacia Engine (fase 2)
class EngineSource final : public SimulationSource {
public:
    explicit EngineSource(Config original)
        : original_(std::move(original)), mode_(original_.mode) { rebuild(); }
    Snapshot snapshot() const override { return engine_->snapshot(); }
    void start() override  { if (lc_ == Lifecycle::Ready)   { engine_->start();  lc_ = Lifecycle::Running; } }
    void pause() override  { if (lc_ == Lifecycle::Running) { engine_->pause();  lc_ = Lifecycle::Paused; } }
    void resume() override { if (lc_ == Lifecycle::Paused)  { engine_->resume(); lc_ = Lifecycle::Running; } }
    void stop() override   { if (lc_ != Lifecycle::Ready)   { engine_->stop();   lc_ = Lifecycle::Stopped; } }
    void reset() override  { stop(); rebuild(); }
    void saveResults(const std::filesystem::path& d) const override { engine_->saveResults(d); }
    bool selectMode(SyncMode m) override { if (lc_ != Lifecycle::Ready) return false; mode_ = m; rebuild(); return true; }
    Lifecycle lifecycle() const override { return lc_; }
    SourceCapabilities capabilities() const override { return {true, true, true}; }
    std::string_view label() const override { return "ENGINE"; }
private:
    void rebuild() { engine_.reset(); Config c = original_; c.mode = mode_; engine_ = std::make_unique<Engine>(std::move(c)); lc_ = Lifecycle::Ready; }
    Config original_; SyncMode mode_; std::unique_ptr<Engine> engine_; Lifecycle lc_{Lifecycle::Ready};
};
```

```cmake
# CMake (fase 2): reutiliza el renderer sin tocarlo
add_executable(warehouse_gui src/presentation/gui_main.cpp src/presentation/engine_source.cpp)
target_link_libraries(warehouse_gui PRIVATE warehouse_renderer warehouse_core warehouse_options)
# + copiar assets/ y data/ como en warehouse_preview
```

`gui_main.cpp` puede copiar `preview_main.cpp` (resolución de `--config`/`--assets`) sustituyendo
`PreviewSource` por `EngineSource` y `readConfigFile` por `loadConfig`.

### `loadConfig`

Implementación recomendada (misma validación para CLI, GUI y preview):

```cpp
Config loadConfig(const std::filesystem::path& file) { return readConfigFile(file); }
```

`readConfigFile` lanza `warehouse::ConfigError` (deriva de `std::runtime_error`) con todos los
problemas encontrados.

## 7. Pendientes de fase 2

- `src/concurrency/`: implementar `Engine` (4 hilos, monitor FIFO de pedidos, semáforos de
  recarga (2) y entrega (2) asociados a estaciones físicas, cola de eventos productor-consumidor,
  inventario con modo mutex/spinlock, movimiento atómico, detección de ciclos de espera,
  pausa en puntos seguros, stop con join, snapshot consistente, `saveResults`), y `loadConfig`.
- CMake: `warehouse_core` (logic + config + Threads::Threads + JSON), `warehouse_cli`,
  `warehouse_gui` (renderer + core). Sacar `warehouse_preview`/`warehouse_preview_source` del
  producto final (mantener `PreviewScenario` como fixture de pruebas si se desea).
- `tests/concurrency/`, `tests/integration/`, persistencia JSON/CSV, experimentos mutex vs
  spinlock, documentación de políticas, sanitizers con hilos reales.
- Decidir si `data/warehouse.json` necesita más pedidos para experimentos (el formato ya admite
  cualquier cantidad).

## 8. Problemas detectados y limitaciones

- **Raylib 5.5 no carga BMP por defecto.** Resuelto compilando el tarball fijado con
  `SUPPORT_FILEFORMAT_BMP=1`. Un Raylib del sistema probablemente no cargará los sprites.
- **Fuente por defecto de Raylib sin tildes**: los textos de la GUI son ASCII.
- La demo detectó un **livelock** (dos robots esquivándose simétricamente). Se resolvió en la
  preview con cesión por prioridad; el motor real necesitará su propia política (dependencias
  robot→ocupante, envejecimiento, desvío) según el contrato. No reutilizar la de la preview como
  solución de concurrencia.
- Los BMP son de 32 bpp (no 24); el fondo magenta se elimina en memoria.
- Los sprites no tienen vistas laterales: se usa el fotograma 0 estático (aceptado para MVP).
- `PreviewSource::update()` limita a 4 pasos por frame: si la GUI se congela, la demo no "salta".
- La prueba de humo de la GUI requiere display (WSLg/X11 o `xvfb-run ctest ...`); por eso está
  detrás de `WAREHOUSE_GUI_TESTS`.
- FetchContent necesita red **al configurar** si no hay paquetes del sistema ni
  `FETCHCONTENT_SOURCE_DIR_*`. Los ejecutables nunca descargan nada.
- No verificado en Windows nativo (el toolchain MinGW local era antiguo); la plataforma objetivo
  es Linux.
