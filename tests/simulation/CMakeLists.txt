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

# Prueba de humo de la GUI: abre warehouse_preview, ejecuta un guion de
# controles (iniciar, pausar, reanudar, detener, guardar, reiniciar, cambiar
# modo, iniciar), exige los cuatro BMP de robot, guarda una captura y cierra.
# Requiere display (X11/Wayland/WSLg o xvfb-run); por eso es opcional.
if(WAREHOUSE_GUI AND WAREHOUSE_GUI_TESTS)
  set(_gui_tmp ${CMAKE_CURRENT_BINARY_DIR}/tmp/gui)
  add_test(NAME preview_gui_smoke
    COMMAND warehouse_preview --frames 300 --require-sprites
            --script "start@1,pause@60,resume@90,stop@150,save@160,reset@170,spinlock@175,start@180"
            --out ${_gui_tmp} --screenshot ${_gui_tmp}/preview.png
    WORKING_DIRECTORY $<TARGET_FILE_DIR:warehouse_preview>)
  set_tests_properties(preview_gui_smoke PROPERTIES TIMEOUT 60 LABELS "gui" FIXTURES_SETUP gui_run)
  add_test(NAME preview_gui_outputs
    COMMAND ${CMAKE_COMMAND} -E sha256sum ${_gui_tmp}/preview.png ${_gui_tmp}/preview_metrics.csv)
  set_tests_properties(preview_gui_outputs PROPERTIES TIMEOUT 10 LABELS "gui" FIXTURES_REQUIRED gui_run)
endif()
