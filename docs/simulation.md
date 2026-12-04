# Simulación, navegación y presentación (fase 1)

Este documento describe la parte de fase 1: lógica geométrica pura, configuración, assets y la
interfaz Raylib. El motor concurrente (fase 2) no está aquí; la GUI funciona hoy sobre una
fuente de snapshots de demostración y está preparada para conectarse a `Engine` sin cambios
en el renderer.

## 1. Arquitectura

```
                 +----------------------------+
                 |  include/warehouse/        |   tipos por valor, sin Raylib
                 |  contracts.hpp  engine.hpp |   (engine.hpp: solo declaraciones)
                 +-------------+--------------+
                               |
   warehouse_logic  -----------+  geometry (A*), robot_logic, enum_names   (sin Raylib, sin hilos)
   warehouse_config -----------+  readConfigFile / parseConfigJson / validateConfig (nlohmann/json)
                               |
   warehouse_ui_model ---------+  SimulationSource (interfaz), Lifecycle, botones, panel, applyControl
   warehouse_preview_source ---+  PreviewScenario + PreviewSource (DEMOSTRACIÓN secuencial)
                               |
   warehouse_renderer ---------+  SpriteAtlas (BMP), drawFrame, runApp      (Raylib)
   warehouse_preview ----------+  main: config + PreviewSource + runApp     (no enlaza Engine)
```

Principios:

- **El renderer no conoce la fuente.** `runApp(SimulationSource&, AppOptions)` lee **un snapshot
  por frame** (copia por valor), dibuja sin locks y traduce la entrada a llamadas de
  `SimulationSource`. Raylib solo se usa en el hilo principal.
- **La preview es una demostración, no un motor.** `PreviewScenario` avanza pasos discretos
  desde `update()` en el hilo de la GUI, sin hilos ni locks. Se etiqueta PREVIEW, y las métricas
  que no mide (`waitNs`, `lockWaitNs`, `deadlocks`) se muestran como **N/D**; `elapsedMs` se
  rotula "Tiempo simulado" (pasos × `stepMs`).
- **Lo testeable va sin Raylib**: modelo de UI, controles, fuente de demostración y validación de
  assets se prueban con `-DWAREHOUSE_GUI=OFF`.

## 2. Navegación (`geometry.hpp`)

- `validGrid`: `width, height > 0` y `cells.size() == width*height` (fila-major `y*width+x`).
- `inBounds` / `walkable`: `Shelf` y `Wall` no son transitables; `Pickup`, `Charge`, `Delivery`
  y `Floor` sí. Fuera de límites o mapa inválido ⇒ `false`.
- `findPath(grid, start, goal, blocked)` — **A\*** con heurística Manhattan (admisible y
  consistente en rejilla de 4 vecinos, por lo que la ruta es óptima):
  - `std::priority_queue` (min-heap), `gScore`, `parent`, conjunto cerrado y reconstrucción
    hacia atrás. Vecinos cardinales en orden fijo: arriba, izquierda, derecha, abajo.
  - **Desempate determinista**: menor `f`, luego menor `h`, luego menor índice fila-major;
    `gScore` solo se actualiza con mejoras estrictas.
  - Ruta **sin** la celda inicial e **incluyendo** el destino; vacía si `start == goal`;
    `nullopt` si es imposible, si el destino es estante/muro o está fuera de límites.
  - `blocked`: celdas ocupadas temporalmente. Se ignoran las que están fuera de límites y la
    celda inicial (ocupada por el propio robot); un destino bloqueado devuelve `nullopt`.
    El mapa nunca se modifica.
- `robot_logic.hpp`:
  - `chooseTarget(grid, from, type)`: recorre las celdas del tipo en orden fila-major y elige la
    de **ruta A\* más corta** (no Manhattan); empate ⇒ la primera en fila-major. Ignora destinos
    inalcanzables; `nullopt` si no hay ninguno.
  - `batteryAfterMove(b)`: `b-1`, saturado a 0.
  - Ambas son puras: sin hilos, sin sleeps, sin I/O. El motor decide cuándo usarlas.

Pruebas (`geometry_tests`, `robot_logic_tests`): inicio==destino, caminos imposibles, regiones
desconectadas, sin diagonales, desvío óptimo, bloqueados, destino bloqueado, ruta exacta en mapa
abierto (desempate) y **400 pares aleatorios con semilla fija comparados contra un BFS de
referencia** en el mapa real.

## 3. Configuración (`data/warehouse.json`)

Formato: `width`, `height`, `cells` (arreglo plano de nombres `Tile`, una fila por línea),
`starts` (4 × `{x,y}`), `inventory` (`sku`, `pickup`, `stock`), `orders` (`id`, `sku`), `stepMs`,
`chargeMs`, `mode` (`"mutex"`/`"spinlock"`).

```
####################      Mapa 20x16
#..................#      C = Charge (1,2) (1,12)
#C.SSSS..SSSS..SS.D#      D = Delivery (18,2) (18,12)
#..P........P......#      P = Pickup, cada uno bajo su estante:
#..................#          TORNILLO(3,3) TUERCA(12,3) CABLE(6,6)
#..SSSS..SSSS..SS..#          SENSOR(15,6) MOTOR(3,10) BATERIA(12,10)
#.....P........P...#      Starts: (3,14) (7,14) (12,14) (16,14)
#..................#
#..................#      Pasillos de 2 celdas y corredores verticales
#..SSSS..SSSS..SS..#      en x=1-2, 7-8, 13-14, 17-18: siempre hay
#..P........P......#      ruta alternativa (probado bloqueando cada
#..................#      celda de pasillo).
#C.SSSS..SSSS..SS.D#
#..................#
#..................#
####################
```

16 pedidos; MOTOR (stock 2, 3 pedidos) y BATERIA (stock 1, 2 pedidos) fuerzan **2 rechazos** por
falta de stock.

`warehouse_config` valida y rechaza con mensajes claros: tamaño de `cells`, starts (límites,
transitables, distintos), ≥ 2 Charge/Delivery/Pickup, inventario (SKU no vacío y único, pickup
sobre celda `Pickup`, stock ≥ 0), pedidos (id > 0 único, SKU conocido), `stepMs > 0`,
`chargeMs ≥ 0`, nombres de `Tile`/`mode` y conectividad de starts y estaciones.

## 4. Recursos gráficos

Origen y licencia en [assets/CREDITS.md](../assets/CREDITS.md). Los BMP están en
`assets/bitsnbots/resource/` sin modificar.

**Inspección de fotogramas** (`botXxx.32x32.bmp`, 32x384 = 12 fotogramas, origen
`(0, frame*32, 32, 32)`), revisados visualmente ampliados:

| Fotogramas | Contenido |
|---|---|
| 0–3 | Vista frontal, pequeña animación de ojos/antena |
| 4–7 | Vista trasera |
| 8–11 | Silueta de color que se desvanece (teletransporte) |

No hay vistas laterales, así que no se infiere dirección: el MVP usa el **fotograma 0 estático**
por color. Los robots se distinguen por sprite de color original, etiqueta R1–R4, borde de celda
ocupada y fila del panel. `goalBlue`/`goalGreen` (32x128, 4 fotogramas de una plataforma) se usan
como fondo de Charge y Delivery. `sampleTiles.64x64.bmp` se revisó y no se usa (no aporta un suelo
adecuado); suelo, muros, estanterías y cajas son primitivas.

Formato real: BMP de **32 bpp** (BI_RGB) con fondo magenta `(255,0,255)`.

**Carga** (`SpriteAtlas`, RAII): `LoadImage` → `ImageFormat(R8G8B8A8)` solo en memoria → si el
píxel (0,0) es magenta, `ImageColorReplace(magenta, BLANK)` → `LoadTextureFromImage` →
`TEXTURE_FILTER_POINT` → `UnloadImage` (guardia RAII, también en errores). Carga única; texturas
liberadas al destruir el atlas, que vive en un bloque que termina **antes** de `CloseWindow`.
Si falta un BMP: error explícito en consola y en pantalla, y una primitiva de diagnóstico
(círculo con "?"); `--require-sprites` hace fallar el proceso para la aceptación gráfica.

**Raylib 5.5 no carga BMP por defecto** (`SUPPORT_FILEFORMAT_BMP` comentado en `config.h`); el
CMake del proyecto lo habilita al compilar el tarball fijado.

## 5. Interfaz (1280x720)

![Ejecutando](img/preview_running.png)

- Cuadrícula 20x16 de 32 px (640x512) en `(24, 84)`; panel lateral desde x=688.
- **Estantería** (no transitable): rectángulo marrón con baldas (`DrawRectangle` +
  `DrawRectangleLines`). **Mercancía**: caja de cartón sobre el estante contiguo al pickup con
  etiqueta `xN` (unidades sin recoger; `x0` en rojo y caja atenuada).
- **Pickup** (transitable): celda amarilla con borde, letra **P**, flecha y SKU abreviado.
- **Charge**: celda azul, plataforma `goalBlue`, **rayo** y letra **C**.
- **Delivery**: celda verde, plataforma `goalGreen`, **check** y letra **D**.
  Se distinguen por símbolo, letra, color y leyenda, no solo por color.
- **Robots**: sprite, etiqueta R1–R4, borde de celda ocupada, barra de batería, indicador
  `!` en espera, rayo al cargar, caja pequeña si lleva carga, ruta opcional (líneas, tecla V).
  Movimiento discreto, sin interpolación entre celdas.
- **Panel**: estado (LISTO/EJECUTANDO/PAUSADO/DETENIDO), controles con atajos, selector
  mutex/spinlock habilitado solo antes de iniciar, métricas en dos columnas (pendientes,
  completados, rechazados, en curso, movimientos, bloqueados con %, ciclos de espera, esperas
  en ms, tiempo, modo, comprobación de contabilidad), robots (estado, batería, pedido, carga,
  posición, longitud de ruta) e inventario. Denominadores cero se muestran como "-".
- **Guardar**: si la fuente no está detenida se indica "snapshot PARCIAL"; tras Detener,
  "exportación final".

![Final](img/preview_final.png)

Capturas reales tomadas con `warehouse_preview --frames N --screenshot` en WSLg (Mesa llvmpipe).

## 6. Fuente de demostración (`PreviewScenario`)

Política (solo para la preview; el motor real define la suya en fase 2):

1. Robots en orden de ID en cada paso; cada uno ve las posiciones ya actualizadas, por lo que
   nunca hay dos robots en una celda ni intercambios.
2. Pedido FIFO: sin stock ⇒ rechazo una sola vez. Antes de aceptar, **recarga preventiva** si la
   batería no cubre pickup → entrega → estación de carga + margen (6).
3. En el pickup descuenta una unidad (nunca negativo) y va a la entrega más cercana
   (`chooseTarget`); si no hubiera entrega posible devuelve la unidad una vez.
4. Bloqueo: el robot prioritario (con pedido > hacia recarga > libre; empate por ID) recalcula
   la ruta evitando a los demás tras 2 pasos; el no prioritario cede apartándose a una celda
   libre fuera de la ruta del otro (choque frontal o tras 6 pasos). Esto evitó un livelock real
   detectado por las pruebas.
5. Sin pedidos: recarga si batería < 50, y libera estaciones volviendo a su start.

`preview_tests` comprueba en cada paso: celdas únicas, sin intercambios, movimiento de ≤ 1
celda, stock ≥ 0, `submitted == completed + rejected + pending + inFlight` y conservación
`stock inicial = stock + transportadas + entregadas`; además que termina con 14 completados y
2 rechazados, que se ejercita la recarga y que es determinista.
