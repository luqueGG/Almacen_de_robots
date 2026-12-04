cmake_minimum_required(VERSION 3.20)
project(AlmacenDeRobots VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAREHOUSE_GUI "Compilar los targets con Raylib (warehouse_preview)" ON)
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

# ---------------------------------------------------------------------------
# Presentacion con Raylib (solo WAREHOUSE_GUI=ON).
# ---------------------------------------------------------------------------
if(WAREHOUSE_GUI)
  warehouse_require_raylib()
  add_library(warehouse_renderer
    src/presentation/textures.cpp)
  target_include_directories(warehouse_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/presentation)
  target_link_libraries(warehouse_renderer
    PUBLIC warehouse_logic raylib
    PRIVATE warehouse_options)
endif()

# ---------------------------------------------------------------------------
# Pruebas (fase 1: tests/simulation). Fase 2 agrega tests/concurrency e
# tests/integration.
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  add_subdirectory(tests/simulation)
endif()
