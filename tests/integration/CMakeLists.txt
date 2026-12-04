add_executable(engine_tests engine_tests.cpp)
target_include_directories(engine_tests PRIVATE ${PROJECT_SOURCE_DIR}/tests/simulation)
target_link_libraries(engine_tests PRIVATE warehouse_core nlohmann_json::nlohmann_json warehouse_options)
target_compile_definitions(engine_tests PRIVATE
  WAREHOUSE_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  WAREHOUSE_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp")
add_test(NAME engine_tests COMMAND engine_tests)
set_tests_properties(engine_tests PROPERTIES TIMEOUT 25 LABELS integration)

add_test(NAME cli_tests COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:warehouse_cli>
  -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
  -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/tmp/cli
  -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_tests.cmake)
set_tests_properties(cli_tests PROPERTIES TIMEOUT 15 LABELS integration)
