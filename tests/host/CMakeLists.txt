cmake_minimum_required(VERSION 3.16)
project(rlcd_gb_host_tests C)

set(CMAKE_C_STANDARD 11)

# 与被测固件共用同一份源码（单一事实来源）
add_library(gb_common STATIC
    ../../components/gb_common/dither.c
)
target_include_directories(gb_common PUBLIC
    ../../components/gb_common/include
)

add_executable(test_main test_main.c)
target_link_libraries(test_main PRIVATE gb_common)
target_compile_options(test_main PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME host_unit COMMAND test_main)
