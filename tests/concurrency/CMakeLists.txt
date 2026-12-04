add_executable(concurrency_tests resources_tests.cpp)
target_include_directories(concurrency_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src/concurrency ${PROJECT_SOURCE_DIR}/tests/simulation)
target_link_libraries(concurrency_tests PRIVATE warehouse_core warehouse_options)
add_test(NAME concurrency_tests COMMAND concurrency_tests)
set_tests_properties(concurrency_tests PROPERTIES TIMEOUT 15 LABELS concurrency)

# Se ejecuta de forma explícita con el protocolo de docs/experiments.md.
add_executable(inventory_benchmark inventory_benchmark.cpp)
target_include_directories(inventory_benchmark PRIVATE ${PROJECT_SOURCE_DIR}/src/concurrency)
target_link_libraries(inventory_benchmark PRIVATE warehouse_core warehouse_options)
