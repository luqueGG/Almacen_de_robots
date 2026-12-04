# Pruebas de fase 1: logica pura (sin GUI, sin hilos). Cada ejecutable es un
# test CTest con timeout; ninguno depende de sleeps para afirmar orden.
function(warehouse_add_test name)
  cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})
  add_executable(${name} ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE ${ARG_LIBS} warehouse_options)
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 30 LABELS "simulation")
endfunction()

warehouse_add_test(contracts_tests SOURCES contracts_tests.cpp LIBS warehouse_logic)
warehouse_add_test(geometry_tests SOURCES geometry_tests.cpp LIBS warehouse_logic)
warehouse_add_test(robot_logic_tests SOURCES robot_logic_tests.cpp LIBS warehouse_logic)
warehouse_add_test(config_tests SOURCES config_tests.cpp LIBS warehouse_config nlohmann_json::nlohmann_json)
target_compile_definitions(config_tests PRIVATE WAREHOUSE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
warehouse_add_test(asset_tests SOURCES asset_tests.cpp LIBS warehouse_logic)
target_include_directories(asset_tests PRIVATE ${PROJECT_SOURCE_DIR}/src/presentation)
target_compile_definitions(asset_tests PRIVATE WAREHOUSE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
warehouse_add_test(preview_tests SOURCES preview_tests.cpp
  LIBS warehouse_preview_source warehouse_ui_model warehouse_config)
target_compile_definitions(preview_tests PRIVATE
  WAREHOUSE_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  WAREHOUSE_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp")
