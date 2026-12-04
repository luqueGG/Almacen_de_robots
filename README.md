# Almacén de robots

Simulador académico de un almacén concurrente para **Sistemas Operativos**: cuatro robots
autónomos (R1–R4, azul, verde, rojo y violeta), pedidos, inventario, estaciones limitadas de
recarga y entrega, y evidencia experimental de sincronización. C++20, CMake, Raylib, STL.

> **Estado: fase 1 (0–50 %).** Esta rama entrega la base: contratos, navegación A*, reglas
> puras, configuración de ejemplo, assets y la interfaz gráfica sobre una fuente de snapshots
> de **demostración** (`warehouse_preview`, etiqueta PREVIEW). El motor concurrente real
> (`Engine`, CLI, GUI final, experimentos) corresponde a la fase 2. Ver
> [docs/handoff.md](docs/handoff.md).

![Preview](docs/img/preview_running.png)

## Requisitos

- Linux (plataforma principal; verificado en Ubuntu 24.04 sobre WSL2), GCC ≥ 13 o Clang con C++20.
- CMake ≥ 3.20.
- Con GUI: dependencias de desarrollo X11/OpenGL de Raylib
  (`sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`).
- Dependencias de terceros con versión fijada (se resuelven al **configurar**, nunca en ejecución):
  nlohmann/json 3.11.3 y Raylib 5.5. Ver [Dependencias](#dependencias-y-compilación-sin-red).

## Compilar y probar

Sin GUI (no necesita Raylib ni display):

```bash
cmake -S . -B build -DWAREHOUSE_GUI=OFF -DBUILD_TESTING=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Con GUI (entorno gráfico):

```bash
cmake -S . -B build-gui -DWAREHOUSE_GUI=ON -DBUILD_TESTING=ON
cmake --build build-gui -j
ctest --test-dir build-gui --output-on-failure
# Prueba de humo de la ventana (requiere display; opcional):
cmake -S . -B build-gui -DWAREHOUSE_GUI_TESTS=ON && ctest --test-dir build-gui -L gui --output-on-failure
```

Sanitizers en builds separados: `-DWAREHOUSE_SANITIZE=address` (ASan+UBSan) o
`-DWAREHOUSE_SANITIZE=thread` (TSan).

## Ejecutar la preview

```bash
cd build-gui && ./warehouse_preview            # usa data/ y assets/ copiados junto al ejecutable
# o desde la raíz del repositorio:
./build-gui/warehouse_preview --config data/warehouse.json --assets assets
```

Controles: **Espacio** iniciar/pausar/reanudar, **T** detener, **R** reiniciar, **G** guardar
resultados (en `results/preview/`), **M** alternar mutex/spinlock (solo antes de iniciar),
**V** mostrar/ocultar rutas, **Esc/Q** salir. También con el ratón en el panel lateral.

Opciones: `--out DIR`, `--frames N` (cerrar tras N frames), `--screenshot F.png`,
`--script start@1,pause@60,...` (guion de controles para pruebas), `--require-sprites`.

## Estructura

| Ruta | Contenido |
|---|---|
| `include/warehouse/` | Contratos compartidos (`contracts.hpp`), `geometry.hpp`, `robot_logic.hpp`, `engine.hpp` (solo declaraciones), `config_io.hpp`, `enum_names.hpp` |
| `src/simulation/` | A*, reglas puras, cargador/validador de configuración |
| `src/presentation/` | Interfaz `SimulationSource`, fuente de demostración, modelo de UI, texturas, renderer y bucle de la GUI |
| `tests/simulation/` | Pruebas CTest de fase 1 (sin GUI) y prueba de humo opcional |
| `data/warehouse.json` | Mapa 20x16, starts, inventario, pedidos y tiempos |
| `assets/` | Sprites originales de Bits & Bots (CC0) y [CREDITS.md](assets/CREDITS.md) |
| `docs/` | [simulation.md](docs/simulation.md) (arquitectura visual, A*, recursos) y [handoff.md](docs/handoff.md) |

## Dependencias y compilación sin red

`cmake/Dependencies.cmake` fija versiones y hashes SHA-256:

- **nlohmann/json 3.11.3**: primero `find_package` (p. ej. `sudo apt install nlohmann-json3-dev`);
  si no existe, descarga el tarball fijado al configurar.
- **Raylib 5.5**: se compila desde el tarball fijado porque la configuración por defecto de
  Raylib 5.5 **no** carga BMP (`SUPPORT_FILEFORMAT_BMP` está comentado) y los sprites son BMP;
  el script lo habilita. `-DWAREHOUSE_USE_SYSTEM_RAYLIB=ON` usa uno instalado (debe tener BMP).

Sin red: descargue una vez los tarballs y configure con
`-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=/ruta/json -DFETCHCONTENT_SOURCE_DIR_RAYLIB=/ruta/raylib-5.5`
(directorios ya extraídos), o compile con `-DWAREHOUSE_GUI=OFF`, que no necesita Raylib.

## Licencias

Código: MIT ([LICENSE](LICENSE)). Sprites: Bits & Bots Art Pack de MoikMellah, CC0 1.0
([assets/CREDITS.md](assets/CREDITS.md)).
