# Motor concurrente

`warehouse_core` contiene `Engine` y comparte el cargador y A* de fase 1. La CLI y la
GUI reciben un `Config` por valor. La GUI reutiliza el renderer y crea otra instancia
al reiniciar o cambiar el modo en estado inicial.

| Mecanismo | Implementación | Uso |
|---|---|---|
| Monitor FIFO | `OrderMonitor` en `src/concurrency/resources.hpp` | Cola de pedidos bajo mutex, con predicado, aviso al encolar y cierre cooperativo. |
| Mutex | `Inventory` en `resources.hpp`, `Engine::Impl` en `engine_impl.hpp` | Protege el stock en modo Mutex y serializa ocupación, estado, ciclo de vida y guardados según su ámbito. |
| Spinlock | `SpinLock` e `Inventory` en `resources.hpp` | Sustituye al mutex solo en la misma operación de inventario. Usa `atomic_flag`, acquire/release y `yield` mientras está ocupado. |
| Semáforos | `StationSemaphore` y `Permit` en `resources.hpp`, asignación en `movement.cpp` | Dos permisos de recarga y dos de entrega, asociados a celdas distintas. RAII devuelve permisos al salir, cancelar una reserva futura o cerrar. |
| Paso de mensajes | `Messages` en `resources.hpp`, productor en `engine.cpp` | Cuatro productores y un consumidor. El consumidor drena al cierre. La secuencia la asigna la cola al publicar. |
| Atómicos | `engine_impl.hpp` y `resources.hpp` | Telemetría con `fetch_add` relajado. Señales simples de interrupción y desplazamiento para despertar a trabajadores ociosos. |

```mermaid
flowchart LR
    C["GUI o CLI"] -->|control y snapshot| E["Engine"]
    C -->|exportación| P["JSON y CSV"]
    E -->|arranca y espera| R["4 hilos de robot"]
    Q["Monitor FIFO"] -->|pedidos| R
    R -->|reservan y se mueven| W["Ocupación y estaciones"]
    R -->|recogen| I["Inventario"]
    R -->|publican eventos| M["Cola de mensajes"]
    M --> A["Hilo consumidor"]
    E -->|copia consistente| P
```

## Orden de locks y cancelación

1. El mutex de control serializa `start`, `pause`, `resume` y `stop`. El de
   persistencia serializa los guardados de una misma instancia. Los trabajadores no
   toman esos mutex.
2. La barrera de snapshot es un `shared_mutex`. Las recogidas toman un acceso compartido
   desde antes de medir la adquisición del lock de inventario hasta después de publicar la
   carga del robot. Los cambios breves que necesitan estado y cola siguen el orden **barrera
   → estado → monitor o mensajes**. La transacción de stock suelta el lock de inventario
   antes de tomar el lock de estado. Distintos trabajadores pueden competir en el mismo lock
   de inventario.
3. Capturar un snapshot toma la barrera en exclusivo y después el lock de estado. La exportación
   copia también el monitor, los pedidos en curso y el historial de eventos, incluidos los
   mensajes pendientes de consumo. El consumidor solo usa el lock de mensajes. La escritura
   empieza cuando termina la captura y se han soltado los locks de simulación.
4. A* trabaja sobre el mapa inmutable y una copia de posiciones y reservas. La adquisición de
   semáforos se intenta antes de tomar el lock de estado. Las esperas del motor usan variables
   de condición que liberan su mutex y permiten observar pausa y parada. Los cuatro
   trabajadores confirman la pausa, incluso si están ociosos o cargando.
5. `stop` cierra el monitor y despierta a los trabajadores, hace `join` fuera de los locks de
   simulación y después cierra y drena los mensajes. Un fallo de un trabajador inicia esa
   cancelación y queda en los eventos y la exportación. El primer `stop` que observa el fallo
   lo comunica al llamador tras el `join`. El destructor completa el cierre si el usuario
   sale sin llamar a `stop`.

## Invariantes

- Un movimiento comprueba bajo el mismo mutex que la celda de destino es libre, adyacente y
  transitable. Actualizar la posición reclama el destino y libera el origen. La batería se
  descuenta en esa transacción. Una reserva de estación ajena bloquea el tránsito por esa celda.
- `submitted = completed + rejected + pending + inFlight`. La asignación cambia de cola a
  robot en una operación indivisible. Los pedidos iniciales se contabilizan al arrancar.
  Un ID aceptado sigue registrado aunque el pedido termine.
- En cada SKU, **stock inicial = stock actual + unidades en tránsito + entregas**. Una recogida
  descuenta una unidad solo si hay stock. La entrega requiere presencia física en una estación
  reservada. El cierre conserva pedidos pendientes y en curso, con el SKU y la marca de carga.
- Cada tipo de estación tiene como máximo dos permisos y cada permiso activo identifica una
  celda física. Ocupar una estación en servicio exige reserva previa. Un robot puede atravesar
  estaciones libres cuando su ruta lo requiere. Liberar un permiso conserva cualquier
  ocupación física que corresponda.

## Energía, bloqueos y límites

- La energía necesaria para recoger incluye el camino hasta el SKU, el mejor trayecto a una
  entrega con regreso a recarga y tres movimientos de margen. Antes de reservar una entrega
  se vuelve a comprobar la energía para llegar y alcanzar recarga con dos movimientos de
  margen. La ruta elegida debe caber en ese presupuesto. Si hace falta recargar después de
  recoger, el robot mantiene su carga. Una tarea que sigue fuera de autonomía tras recargar se
  rechaza antes de recoger, o detiene la ejecución con diagnóstico si ya lleva mercancía.
- Un bloqueo registra la arista del robot al ocupante o titular de la reserva. Se detecta un
  ciclo siguiendo esas aristas. Si existe un paso lateral a una celda libre con autonomía
  suficiente, cede un miembro con menor antigüedad de espera, con preferencia de paso para
  el ID menor en empates. También puede ceder un robot ocioso que obstruye un paso. Se
  cancela su reserva futura cuando procede y el robot ejecuta el desvío como otro movimiento
  comprobado. La cesión deja tiempo para que el robot beneficiado avance.
- Las esperas acotadas reintentan con un intervalo dependiente de `stepMs` y del ID. El
  vigilante usa tiempo activo. En movimiento exige reducir la distancia restante durante
  una ventana de al menos 500 ms, ampliada según `stepMs` y `chargeMs`. La ventana de
  reserva permite que un titular llegue y termine el servicio. Existe también un límite por
  pedido para sucesivas recuperaciones. Un corredor sin hueco puede terminar con diagnóstico
  y con la mercancía explícitamente en tránsito. No se garantiza resolución universal
  ni ausencia formal de inanición.

## Métricas y exportación

- `elapsed_ms` es el tiempo monotónico activo entre arranque y parada, sin los intervalos en
  pausa, truncado a milisegundos. `throughput_per_sec` divide entregas por ese tiempo en
  segundos y vale cero si el tiempo registrado es cero.
- `wait_ns` suma el tiempo activo en los reintentos de movimiento, reservas, salida de
  estación y cesión. El tiempo entre pasos exitosos, el servicio de recarga y el tiempo
  ocioso en el monitor quedan fuera. `lock_wait_ns` suma la adquisición del lock de
  inventario en todos los intentos de recogida.
- `blocked_moves` cuenta intentos de movimiento sin paso libre. `deadlocks` cuenta los
  ciclos físicos detectados en el grafo de espera. El reloj de los eventos es monotónico,
  en nanosegundos relativos al arranque, e incluye pausas.
- `inventory.json` contiene el stock. `snapshot.json` identifica pedidos pendientes y
  activos, robots, carga y métricas. `metrics.csv` y `events.csv` contienen la telemetría.
  Cada archivo se termina en un directorio temporal y se publica con `rename`. Una
  exportación de varios archivos no es una transacción conjunta. Los archivos sirven para
  auditoría y el motor no restaura una sesión desde ellos.
