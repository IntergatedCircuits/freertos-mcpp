# SPDX-License-Identifier: MIT
# Host test entry: builds the library against the FreeRTOS POSIX port.
#
#   cmake -S tests -B build/tests [-DFREERTOS_KERNEL_PATH=<FreeRTOS-Kernel V11 checkout>]
#   cmake --build build/tests -j 8
#   ctest --test-dir build/tests
#
# For every configuration variant (tests/host/configs/<variant>):
# - build checks, for every C++ standard: compiles the library sources, one translation unit
#   per public header and tests/compile/instantiate.cpp with -Wall -Wextra -Werror,
#   then links them into an image;
# - runtime tests: runs the Unity test suite in tests/common on the scheduler.
cmake_minimum_required(VERSION 3.24)
project(freertos-mcpp-tests LANGUAGES C CXX)

set(FREERTOS_MCPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
cmake_path(NORMAL_PATH FREERTOS_MCPP_ROOT)

set(FREERTOS_KERNEL_PATH "" CACHE PATH
    "FreeRTOS-Kernel source directory; fetched from GitHub when empty")
set(FREERTOS_KERNEL_TAG "V11.2.0" CACHE STRING "FreeRTOS-Kernel tag to fetch")
set(FREERTOS_MCPP_TEST_VARIANTS "full;static_only;minimal" CACHE STRING
    "FreeRTOSConfig.h variants to build (tests/host/configs/<variant>)")
set(FREERTOS_MCPP_TEST_CXX_STANDARDS "14;17;20;23" CACHE STRING
    "C++ standards to build the library with")
set(FREERTOS_MCPP_TEST_RUNTIME_CXX_STANDARD "17" CACHE STRING
    "C++ standard of the runtime tests")
set(UNITY_PATH "" CACHE PATH "Unity source directory; fetched from GitHub when empty")
set(UNITY_TAG "v2.6.1" CACHE STRING "Unity tag to fetch")

if(NOT FREERTOS_KERNEL_PATH)
    include(FetchContent)
    FetchContent_Declare(freertos_kernel
        GIT_REPOSITORY https://github.com/FreeRTOS/FreeRTOS-Kernel.git
        GIT_TAG ${FREERTOS_KERNEL_TAG}
        GIT_SHALLOW TRUE
        # only the sources are needed, not the kernel's own CMake targets
        SOURCE_SUBDIR do-not-add
    )
    FetchContent_MakeAvailable(freertos_kernel)
    set(FREERTOS_KERNEL_PATH "${freertos_kernel_SOURCE_DIR}")
endif()
if(NOT EXISTS "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/port.c")
    message(FATAL_ERROR "FREERTOS_KERNEL_PATH=${FREERTOS_KERNEL_PATH} has no POSIX port")
endif()
message(STATUS "FreeRTOS kernel: ${FREERTOS_KERNEL_PATH}")

if(NOT UNITY_PATH)
    include(FetchContent)
    FetchContent_Declare(unity
        GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
        GIT_TAG ${UNITY_TAG}
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR do-not-add
    )
    FetchContent_MakeAvailable(unity)
    set(UNITY_PATH "${unity_SOURCE_DIR}")
endif()
if(NOT EXISTS "${UNITY_PATH}/src/unity.c")
    message(FATAL_ERROR "UNITY_PATH=${UNITY_PATH} has no src/unity.c")
endif()
message(STATUS "Unity: ${UNITY_PATH}")
add_library(unity STATIC "${UNITY_PATH}/src/unity.c")
target_include_directories(unity SYSTEM PUBLIC "${UNITY_PATH}/src")

find_package(Threads REQUIRED)
include(compile/header_check.cmake)

set(warning_flags -Wall -Wextra -Werror)

file(GLOB library_sources CONFIGURE_DEPENDS "${FREERTOS_MCPP_ROOT}/src/*.cpp")
file(GLOB runtime_test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/common/*.cpp")
# the library's embedded profile
set(embedded_flags $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
freertos_mcpp_header_check_sources(header_check_sources "${CMAKE_CURRENT_BINARY_DIR}/header_check")

enable_testing()

foreach(variant IN LISTS FREERTOS_MCPP_TEST_VARIANTS)
    set(config_dir "${CMAKE_CURRENT_LIST_DIR}/host/configs/${variant}")
    if(NOT EXISTS "${config_dir}/FreeRTOSConfig.h")
        message(FATAL_ERROR "Unknown test variant: ${variant}")
    endif()

    # FreeRTOSConfig.h and the kernel headers
    set(config_target freertos_config_${variant})
    add_library(${config_target} INTERFACE)
    target_include_directories(${config_target} SYSTEM INTERFACE
        "${config_dir}"
        "${CMAKE_CURRENT_LIST_DIR}/host/configs/common"
        "${FREERTOS_KERNEL_PATH}/include"
        "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix"
        "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/utils"
    )
    target_link_libraries(${config_target} INTERFACE Threads::Threads)

    # the kernel with the POSIX port, and the port additions
    set(kernel_target freertos_kernel_${variant})
    add_library(${kernel_target} STATIC
        "${FREERTOS_KERNEL_PATH}/event_groups.c"
        "${FREERTOS_KERNEL_PATH}/list.c"
        "${FREERTOS_KERNEL_PATH}/queue.c"
        "${FREERTOS_KERNEL_PATH}/stream_buffer.c"
        "${FREERTOS_KERNEL_PATH}/tasks.c"
        "${FREERTOS_KERNEL_PATH}/timers.c"
        "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/port.c"
        "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/utils/wait_for_event.c"
        host/port_shim.c
    )
    target_link_libraries(${kernel_target} PUBLIC ${config_target})
    file(STRINGS "${config_dir}/FreeRTOSConfig.h" dynamic_allocation
        REGEX "^#define[ \t]+configSUPPORT_DYNAMIC_ALLOCATION[ \t]+1")
    if(dynamic_allocation)
        target_sources(${kernel_target} PRIVATE "${FREERTOS_KERNEL_PATH}/portable/MemMang/heap_3.c")
    endif()

    foreach(std IN LISTS FREERTOS_MCPP_TEST_CXX_STANDARDS)
        set(suffix ${variant}_cxx${std})

        # the library itself: an object library, so every source ends up in the image
        add_library(freertos_mcpp_${suffix} OBJECT
            ${library_sources}
            "${FREERTOS_MCPP_ROOT}/src/helpers/tasks_static.c"
        )
        target_include_directories(freertos_mcpp_${suffix} PUBLIC "${FREERTOS_MCPP_ROOT}/include")
        target_link_libraries(freertos_mcpp_${suffix} PUBLIC ${config_target})
        target_compile_options(freertos_mcpp_${suffix} PRIVATE ${warning_flags})
        set_target_properties(freertos_mcpp_${suffix} PROPERTIES
            CXX_STANDARD ${std} CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)

        # the optional helpers: compiled only, since they replace the host's allocator
        add_library(freertos_mcpp_helpers_${suffix} OBJECT
            "${FREERTOS_MCPP_ROOT}/src/helpers/malloc_free.c"
            "${FREERTOS_MCPP_ROOT}/src/helpers/new_delete_ops.cpp"
            "${FREERTOS_MCPP_ROOT}/src/helpers/runtime_stats_timer.c"
        )
        target_link_libraries(freertos_mcpp_helpers_${suffix} PRIVATE ${config_target})
        target_compile_options(freertos_mcpp_helpers_${suffix} PRIVATE ${warning_flags})
        set_target_properties(freertos_mcpp_helpers_${suffix} PROPERTIES
            CXX_STANDARD ${std} CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)

        # compile checks, linked into an image
        add_executable(build_check_${suffix}
            ${header_check_sources}
            compile/instantiate.cpp
            host/build_check_main.cpp
        )
        target_link_libraries(build_check_${suffix} PRIVATE
            freertos_mcpp_${suffix} ${kernel_target})
        target_compile_options(build_check_${suffix} PRIVATE ${warning_flags})
        set_target_properties(build_check_${suffix} PROPERTIES
            CXX_STANDARD ${std} CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)

        add_dependencies(build_check_${suffix} freertos_mcpp_helpers_${suffix})
        add_test(NAME build_check_${suffix} COMMAND build_check_${suffix})
    endforeach()

    # runtime tests
    set(std ${FREERTOS_MCPP_TEST_RUNTIME_CXX_STANDARD})
    add_executable(runtime_test_${variant}
        ${library_sources}
        "${FREERTOS_MCPP_ROOT}/src/helpers/tasks_static.c"
        ${runtime_test_sources}
        host/platform_host.cpp
    )
    target_include_directories(runtime_test_${variant} PRIVATE
        "${FREERTOS_MCPP_ROOT}/include" common)
    target_link_libraries(runtime_test_${variant} PRIVATE ${kernel_target} unity)
    target_compile_options(runtime_test_${variant} PRIVATE ${warning_flags} ${embedded_flags})
    # emulates an interrupt mask register for the tests (tests/host/port_shim.c)
    target_link_options(runtime_test_${variant} PRIVATE
        -Wl,--wrap=xPortSetInterruptMask,--wrap=vPortClearInterruptMask)
    set_target_properties(runtime_test_${variant} PROPERTIES
        CXX_STANDARD ${std} CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    add_test(NAME runtime_test_${variant} COMMAND runtime_test_${variant})
    set_tests_properties(runtime_test_${variant} PROPERTIES TIMEOUT 120)
endforeach()
