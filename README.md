# Almacén de robots

Simulador académico de un almacén concurrente para Sistemas Operativos. Cuatro robots con
hilos propios procesan pedidos FIFO, compiten por el inventario y comparten estaciones de
recarga y entrega. Se usa el mismo motor C++20 desde la CLI y la interfaz Raylib. Los IDs
0–3 corresponden a los robots azul, verde, rojo y violeta.

## Requisitos

- Linux, compilador C++20, CMake ≥ 3.20 y soporte de hilos estándar.
- nlohmann/json 3.11.3. Raylib 5.5 solo para la interfaz gráfica.
- Para la GUI en X11, cabeceras de X11/OpenGL. En Ubuntu se instalan con
  `sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`.

## Compilar y probar

```bash
cmake -S . -B build -DWAREHOUSE_GUI=OFF -DBUILD_TESTING=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Con GUI y un display disponible, añada la prueba de la ventana y de los cuatro BMP originales.

```bash
cmake -S . -B build-gui -DWAREHOUSE_GUI=ON -DBUILD_TESTING=ON -DWAREHOUSE_GUI_TESTS=ON
cmake --build build-gui -j
ctest --test-dir build-gui --output-on-failure
```

Los sanitizers usan builds separados con `-DWAREHOUSE_SANITIZE=address` (ASan/UBSan) y
`-DWAREHOUSE_SANITIZE=thread` (TSan).

CMake verifica versiones y hashes al preparar las dependencias. Para configurar sin conexión,
indique los directorios extraídos con `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=/ruta/json`
y, con GUI, `-DFETCHCONTENT_SOURCE_DIR_RAYLIB=/ruta/raylib-5.5`. El build de Raylib
habilita el soporte BMP. `-DWAREHOUSE_USE_SYSTEM_RAYLIB=ON` requiere que el Raylib 5.5
instalado ya lo incluya. Los ejecutables funcionan sin red.

## Ejecutar

```bash
./build/warehouse_cli --config data/warehouse.json --mode mutex --duration-ms 30000 --out results/mutex
./build/warehouse_cli --config data/warehouse.json --mode spinlock --duration-ms 30000 --out results/spinlock
./build-gui/warehouse_gui --config data/warehouse.json
```

La CLI detiene los hilos antes de exportar. El directorio de salida recibe `inventory.json`,
`snapshot.json`, `metrics.csv` y `events.csv`. Tras un fallo interno, la CLI guarda
el estado disponible y devuelve un código distinto de cero.

En la GUI, **Espacio** inicia, pausa o reanuda, **T** detiene, **R** reinicia, **G** guarda,
**M** alterna el modo antes de iniciar, **V** muestra u oculta rutas y **Esc/Q** sale.
El panel lateral ofrece los mismos controles principales. La GUI busca `data/` y
`assets/` en el directorio de ejecución o junto al binario, donde CMake los copia.
Se pueden indicar rutas explícitas con `--config`, `--assets` y `--out`. Guardar durante
la ejecución exporta una captura parcial. El directorio predeterminado es `results/gui/`.

## Documentación

- Motor, mecanismos, locks, recuperación y métricas. [Diseño concurrente](docs/concurrency.md)
- Protocolo experimental, resultados y pruebas de verificación. [Experimentos](docs/experiments.md)
- Navegación y presentación de la primera entrega. [Simulación](docs/simulation.md) · [Handoff](docs/handoff.md)

El código se distribuye bajo MIT. Los sprites de Bits & Bots de MoikMellah son CC0 1.0.
[Licencia](LICENSE) · [Créditos](assets/CREDITS.md)
