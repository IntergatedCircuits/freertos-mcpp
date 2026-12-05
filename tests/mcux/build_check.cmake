# SPDX-License-Identifier: MIT
# MCUXpresso SDK build check, shared by the variant apps (tests/mcux/<variant>).
# Builds the library as the SDK's module (mcux/module.yml, mcux/Kconfig) against the SDK's
# FreeRTOS kernel and Cortex-M ports, with one translation unit per public header,
# tests/compile/instantiate.cpp and a main() that starts a thread. Nothing is run.
#
#   west build -d <build dir> -b <board> tests/mcux/<variant> -- --preset release \
#       [-DFREERTOS_MCPP_CXX_STANDARD=<std>]
#
# Included by the variant's CMakeLists.txt after project().
get_filename_component(FREERTOS_MCPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

if(NOT CONFIG_FREERTOS_MCPP_SHIM)
    message(FATAL_ERROR "the freertos-mcpp module isn't enabled: is it in the west workspace?")
endif()

include("${FREERTOS_MCPP_ROOT}/tests/compile/header_check.cmake")
set(header_check_dir "${CMAKE_CURRENT_BINARY_DIR}/header_check")
freertos_mcpp_header_check_sources(header_check_sources "${header_check_dir}")
foreach(source IN LISTS header_check_sources)
    get_filename_component(name "${source}" NAME)
    mcux_add_source(BASE_PATH "${header_check_dir}" SOURCES "${name}")
endforeach()
mcux_add_source(BASE_PATH "${FREERTOS_MCPP_ROOT}/tests"
    SOURCES compile/instantiate.cpp mcux/main.cpp)

set(test_sources
    ${header_check_sources}
    "${FREERTOS_MCPP_ROOT}/tests/compile/instantiate.cpp"
    "${FREERTOS_MCPP_ROOT}/tests/mcux/main.cpp"
)

# warnings as errors for the library's and the tests' sources, not for the SDK's
file(GLOB library_sources
    "${FREERTOS_MCPP_ROOT}/src/*.cpp"
    "${FREERTOS_MCPP_ROOT}/src/helpers/*.c"
)
set_source_files_properties(${library_sources} ${test_sources}
    TARGET_DIRECTORY ${MCUX_SDK_PROJECT_NAME}
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror"
)
