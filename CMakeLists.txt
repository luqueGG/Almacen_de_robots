cmake_minimum_required(VERSION 3.20)
project(AlmacenDeRobots VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAREHOUSE_GUI "Compilar los targets con Raylib (warehouse_preview)" ON)
option(WAREHOUSE_GUI_TESTS "Registrar pruebas de humo de la GUI en CTest (requiere display)" OFF)
set(WAREHOUSE_SANITIZE "" CACHE STRING "Sanitizers: vacio, 'address' (ASan+UBSan) o 'thread' (TSan)")
set_property(CACHE WAREHOUSE_SANITIZE PROPERTY STRINGS "" address thread)

include(CTest)
include(cmake/Dependencies.cmake)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

# Opciones de compilacion comunes para los targets propios (no para terceros).
add_library(warehouse_options INTERFACE)
if(MSVC)
  target_compile_options(warehouse_options INTERFACE /W4 /permissive-)
else()
  target_compile_options(warehouse_options INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()
if(WAREHOUSE_SANITIZE STREQUAL "address")
  target_compile_options(warehouse_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
  target_link_options(warehouse_options INTERFACE -fsanitize=address,undefined)
elseif(WAREHOUSE_SANITIZE STREQUAL "thread")
  target_compile_options(warehouse_options INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
  target_link_options(warehouse_options INTERFACE -fsanitize=thread)
endif()

# ---------------------------------------------------------------------------
# warehouse_logic: contratos + navegacion + reglas puras. Sin Raylib, sin hilos.
# ---------------------------------------------------------------------------
add_library(warehouse_logic
  src/simulation/enum_names.cpp
  src/simulation/geometry.cpp
  src/simulation/robot_logic.cpp)
target_include_directories(warehouse_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(warehouse_logic PRIVATE warehouse_options)

# ---------------------------------------------------------------------------
# warehouse_config: cargador/validador reutilizable de data/warehouse.json.
# Sin Raylib ni hilos. Fase 2 puede implementar loadConfig sobre el.
# ---------------------------------------------------------------------------
warehouse_require_json()
add_library(warehouse_config src/simulation/config_io.cpp)
target_link_libraries(warehouse_config
  PUBLIC warehouse_logic
  PRIVATE nlohmann_json::nlohmann_json warehouse_options)

find_package(Threads REQUIRED)
add_library(warehouse_core
  src/concurrency/engine.cpp
  src/concurrency/movement.cpp
  src/concurrency/fulfillment.cpp
  src/concurrency/persistence.cpp)
target_link_libraries(warehouse_core
  PUBLIC warehouse_config Threads::Threads
  PRIVATE nlohmann_json::nlohmann_json warehouse_options)

add_executable(warehouse_cli src/concurrency/cli_main.cpp)
target_link_libraries(warehouse_cli PRIVATE warehouse_core warehouse_options)

# ---------------------------------------------------------------------------
# Presentacion sin Raylib (siempre se compila, tambien con WAREHOUSE_GUI=OFF):
#   warehouse_ui_model      interfaz SimulationSource, modelo de botones/panel
#   warehouse_preview_source fuente de snapshots de DEMOSTRACION (secuencial).
#                            Fase 2 la retira del producto y la deja como fixture.
# ---------------------------------------------------------------------------
add_library(warehouse_ui_model
  src/presentation/ui_model.cpp
  src/presentation/controls.cpp)
target_include_directories(warehouse_ui_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/presentation)
target_link_libraries(warehouse_ui_model PUBLIC warehouse_logic PRIVATE warehouse_options)

add_library(warehouse_preview_source
  src/presentation/preview_scenario.cpp
  src/presentation/preview_source.cpp)
target_link_libraries(warehouse_preview_source PUBLIC warehouse_ui_model PRIVATE warehouse_options)

# ---------------------------------------------------------------------------
# Presentacion con Raylib (solo WAREHOUSE_GUI=ON).
#   warehouse_renderer  texturas, renderer y bucle App (reutilizable en fase 2)
#   warehouse_preview   ejecutable de fase 1 (no enlaza Engine)
# ---------------------------------------------------------------------------
if(WAREHOUSE_GUI)
  warehouse_require_raylib()
  add_library(warehouse_renderer
    src/presentation/textures.cpp
    src/presentation/renderer.cpp
    src/presentation/app.cpp)
  target_link_libraries(warehouse_renderer
    PUBLIC warehouse_ui_model raylib
    PRIVATE warehouse_options)

  add_executable(warehouse_preview src/presentation/preview_main.cpp)
  target_link_libraries(warehouse_preview PRIVATE
    warehouse_renderer warehouse_preview_source warehouse_config warehouse_options)

  # Assets y configuracion junto al ejecutable: warehouse_preview funciona
  # desde el directorio de build o desde la raiz del repositorio.
  add_custom_command(TARGET warehouse_preview POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:warehouse_preview>/assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/data $<TARGET_FILE_DIR:warehouse_preview>/data
    COMMENT "Copiando assets/ y data/ junto a warehouse_preview")
endif()

# ---------------------------------------------------------------------------
# Pruebas (fase 1: tests/simulation). Fase 2 agrega tests/concurrency e
# tests/integration.
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  add_subdirectory(tests/simulation)
  add_subdirectory(tests/concurrency)
  add_subdirectory(tests/integration)
endif()
