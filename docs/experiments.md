# Experimentos de sincronización

La base verificada en `main` fue `a34e90e7aa250844614108873fd38e5a434cba1f`
(PR #1). Incluye el último commit de código indicado en el handoff,
`419d13c357acfe8c95e085346d7baa300c2daedb`. La compilación base sin GUI
pasó las seis pruebas antes de crear `feature/concurrency`.

## Protocolo

- Linux 6.18.66-1-lts x86-64, Intel Core i5-8300H (8 CPUs lógicas), GCC 16.2.1,
  CMake 4.5.1, nlohmann/json 3.11.3. Binarios de experimentación `RelWithDebInfo`.
- Cinco pares de corridas secuenciales, alternando qué modo comienza cada par.
  Cuatro robots, mismo mapa de 20×16, mismos starts e inventario inicial de 100
  unidades por SKU. Los 256 pedidos repiten la secuencia de la configuración base.
  Cada corrida usa `stepMs=8`, `chargeMs=80` y 4.000 ms de duración solicitada.
  La CLI detiene y une los hilos antes de guardar.
- El microbenchmark usa los mismos modos de `Inventory::take` con un SKU, barrera de
  inicio y cuatro hilos. Cada hilo consume 100.000 unidades, 400.000 en total desde
  stock inicial de 400.000. Mide el tiempo monotónico del lote y la suma del tiempo
  de adquisición de los locks. Ejecuta cinco pares y alterna el orden.

```bash
cmake -S . -B build -DWAREHOUSE_GUI=OFF -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
python3 docs/experiment-results/run.py --build build --out results/experiment-new
```

El script genera la configuración exacta y escribe las cuatro exportaciones por corrida,
más dos CSV consolidados. Use un directorio de salida nuevo por ejecución. En Git se
conservan los [datos del motor](experiment-results/main.csv) y del
[microbenchmark](experiment-results/inventory.csv).

## Resultados del motor

Cada celda presenta media, mediana y desviación estándar muestral, en ese orden.

| Métrica por corrida | Mutex | Spinlock |
|---|---:|---:|
| Pedidos entregados | 43,800 / 44,000 / 0,837 | 44,000 / 44,000 / 1,000 |
| Entregas/s | 10,950 / 11,000 / 0,209 | 11,000 / 11,000 / 0,250 |
| Intentos de movimiento bloqueados | 0,600 / 0,000 / 0,894 | 1,400 / 1,000 / 1,140 |
| Ciclos físicos detectados | 0,000 / 0,000 / 0,000 | 0,000 / 0,000 / 0,000 |
| Espera acumulada de recursos y movimiento (ms) | 1163,408 / 1110,409 / 152,325 | 1081,361 / 1059,674 / 58,307 |
| Adquisición del lock de inventario (µs) | 9,730 / 9,501 / 0,956 | 9,711 / 9,411 / 1,174 |

Las diez corridas devolvieron código 0 y conservaron entre 207 y 210 pedidos pendientes al
corte. Todas mantuvieron la contabilidad de pedidos y la conservación de mercancía por SKU.
La diferencia media fue de 0,05 entregas/s, menor que la dispersión dentro de cada modo.
Los retardos de paso y servicio dominan el tiempo del simulador.

## Resultados del microbenchmark

| Métrica por lote | Mutex | Spinlock |
|---|---:|---:|
| Tiempo de las 400.000 operaciones (ms) | 112,552 / 114,953 / 14,632 | 39,144 / 39,151 / 2,126 |
| Suma de adquisición del lock (ms) | 212,393 / 205,194 / 20,598 | 105,622 / 103,477 / 6,446 |

El spinlock redujo el tiempo de estos lotes aislados en el equipo probado. El microbenchmark
concentra la contención sobre un SKU y mantiene la instrumentación de la transacción de
inventario. El orden de los hilos depende del planificador. El tiempo de CPU quedó fuera de
la medición. Las pruebas muestran tanto recuperación como cancelación segura en corredores
específicos. Una topología y un planificador distintos pueden producir otros resultados.

## Verificación funcional

```bash
cmake -S . -B build -DWAREHOUSE_GUI=OFF -DBUILD_TESTING=ON \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=/tmp/almacen-json-src
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake -S . -B build-gui-local -DWAREHOUSE_GUI=ON -DBUILD_TESTING=ON -DWAREHOUSE_GUI_TESTS=ON \
  -DFETCHCONTENT_SOURCE_DIR_RAYLIB=/tmp/almacen-raylib-src \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=/tmp/almacen-json-src
cmake --build build-gui-local -j
ctest --test-dir build-gui-local --output-on-failure
./build/warehouse_cli --config data/warehouse.json --mode mutex --duration-ms 29000 \
  --out /tmp/almacen-full-original
```

- Sin GUI, 9/9 pruebas. El motor se ejecutó también 12 veces consecutivas con
  `ctest --test-dir build -R engine_tests --repeat until-fail:12 --output-on-failure`.
- Con GUI, 10/10 pruebas en X11, Raylib 5.5 con soporte BMP y ambos archivos de
  dependencias verificados por SHA-256. La prueba de la ventana cargó los cuatro
  sprites originales y automatizó inicio, pausa, reanudación, parada, reinicio,
  cambio de modo y guardado. Verificó movimientos reales en el snapshot exportado
  y una captura de 1280×720. El sandbox no podía abrir `DISPLAY=:0`. La misma
  prueba pasó con acceso al display local.
- Con el mapa y los tiempos originales, la CLI completó 14 pedidos y rechazó
  2 por falta de stock. Terminó con cero pedidos pendientes y cero en curso.

## Sanitizers

Se configuraron compilaciones independientes en Debug usando el mismo directorio de
nlohmann/json 3.11.3. Se ejecutó CTest completo en ambas.

| Build | Opción CMake | Resultado |
|---|---|---|
| `build-asan` | `-DWAREHOUSE_SANITIZE=address` | 9/9 con ASan, UBSan y detección de fugas, sin informes. |
| `build-tsan` | `-DWAREHOUSE_SANITIZE=thread` | 9/9 con TSan, sin informes. |

LeakSanitizer no pudo usar `ptrace` en el sandbox. La suite ASan/UBSan pasó
al repetirla con esa operación disponible.
