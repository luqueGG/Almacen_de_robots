cmake_minimum_required(VERSION 3.20)
project(AlmacenDeRobots VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAREHOUSE_GUI "Compilar los targets con Raylib (warehouse_gui)" ON)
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
# warehouse_config: cargador/validador compartido por el motor y las pruebas.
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
# Interfaz y modelo de presentacion sin Raylib.
# ---------------------------------------------------------------------------
add_library(warehouse_ui_model
  src/presentation/ui_model.cpp
  src/presentation/controls.cpp)
target_include_directories(warehouse_ui_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/presentation)
target_link_libraries(warehouse_ui_model PUBLIC warehouse_logic PRIVATE warehouse_options)

# ---------------------------------------------------------------------------
# Presentacion con Raylib (solo WAREHOUSE_GUI=ON).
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

  add_executable(warehouse_gui
    src/presentation/gui_main.cpp
    src/presentation/engine_source.cpp)
  target_link_libraries(warehouse_gui PRIVATE warehouse_renderer warehouse_core warehouse_options)

  # Assets y configuracion junto al ejecutable: warehouse_gui funciona
  # desde el directorio de build o desde la raiz del repositorio.
  add_custom_command(TARGET warehouse_gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:warehouse_gui>/assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/data $<TARGET_FILE_DIR:warehouse_gui>/data
    COMMENT "Copiando assets/ y data/ junto a warehouse_gui")
endif()

# ---------------------------------------------------------------------------
# Pruebas. La simulacion secuencial se conserva como fixture.
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  add_library(warehouse_preview_source
    src/presentation/preview_scenario.cpp
    src/presentation/preview_source.cpp)
  target_link_libraries(warehouse_preview_source PUBLIC warehouse_ui_model PRIVATE warehouse_options)
  add_subdirectory(tests/simulation)
  add_subdirectory(tests/concurrency)
  add_subdirectory(tests/integration)
endif()
