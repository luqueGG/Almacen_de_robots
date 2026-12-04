# Dependencias con version fijada. Se resuelven SOLO en tiempo de configuracion
# (cmake -S . -B build); los ejecutables nunca descargan nada.
#
# Orden de busqueda para cada dependencia:
#   1. Paquete instalado en el sistema (find_package) con la version exacta.
#   2. Copia local indicada con -DFETCHCONTENT_SOURCE_DIR_<NOMBRE>=/ruta (sin red).
#   3. Descarga del tarball fijado con hash SHA-256 (requiere red al configurar).
include(FetchContent)

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

# nlohmann/json 3.11.3 (solo cabeceras).
function(warehouse_require_json)
  if(TARGET nlohmann_json::nlohmann_json)
    return()
  endif()
  find_package(nlohmann_json 3.11.3 QUIET)
  if(nlohmann_json_FOUND)
    message(STATUS "warehouse: nlohmann_json ${nlohmann_json_VERSION} del sistema")
    return()
  endif()
  message(STATUS "warehouse: nlohmann_json 3.11.3 via FetchContent")
  FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d)
  set(JSON_BuildTests OFF CACHE INTERNAL "")
  set(JSON_Install OFF CACHE INTERNAL "")
  FetchContent_MakeAvailable(nlohmann_json)
endfunction()

# Raylib 5.5 (solo si WAREHOUSE_GUI=ON).
function(warehouse_require_raylib)
  if(TARGET raylib)
    return()
  endif()
  find_package(raylib 5.5 EXACT QUIET)
  if(raylib_FOUND)
    message(STATUS "warehouse: raylib ${raylib_VERSION} del sistema")
    return()
  endif()
  message(STATUS "warehouse: raylib 5.5 via FetchContent")
  FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
    URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
  set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(raylib)
endfunction()
