# SPDX-FileCopyrightText: 2026 Solisynth
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host unit tests for the firmware logic. Separate from the firmware build:
#   cmake -S tests -B build-tests
#   cmake --build build-tests
#   ctest --test-dir build-tests --output-on-failure

cmake_minimum_required(VERSION 3.20)
project(capri_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG        v2.6.1
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(unity)

enable_testing()

set(FW_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

option(CAPRI_TESTS_SANITIZE "Build tests with AddressSanitizer and UBSan" ON)

# One executable per module. Each test_<name>.c includes the module's .c file
# directly, so it can reach the module's static functions and state.
function(capri_add_test name)
    add_executable(test_${name} test_${name}.c fakes/fake_hal.c)
    # fakes/ first: its stm32g0xx_hal.h replaces the real HAL
    target_include_directories(test_${name} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/fakes
        ${FW_DIR}/Core/Inc
        ${FW_DIR}/Core/Src
    )
    target_compile_options(test_${name} PRIVATE -Wall -Wextra -Wno-unused-parameter -g)
    if(CAPRI_TESTS_SANITIZE)
        target_compile_options(test_${name} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all)
        target_link_options(test_${name} PRIVATE -fsanitize=address,undefined)
    endif()
    target_link_libraries(test_${name} PRIVATE unity)
    add_test(NAME ${name} COMMAND test_${name})
endfunction()

capri_add_test(sequencer)
capri_add_test(clock)
capri_add_test(gate)
capri_add_test(inputs)
capri_add_test(nvm)
