cmake_minimum_required(VERSION 3.20)
project(lm_repair_controller_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(logic_tests
    test_logic.c
    ../main/core/light_locator.c
    ../main/core/xy_logic.c
)

target_include_directories(logic_tests PRIVATE ../main/core)

enable_testing()
add_test(NAME logic_tests COMMAND logic_tests)
