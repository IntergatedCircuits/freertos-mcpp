# SPDX-License-Identifier: MIT
# ESP-IDF test app: runs the common Unity suite (tests/common) on the target, and builds
# the header and instantiation checks (tests/compile) with the IDF toolchain.
#
#   idf.py -B <build dir> -DSDKCONFIG=<build dir>/sdkconfig set-target esp32 build
#   python tests/esp-idf/run_qemu.py <build dir>
#
# Options:
#   FREERTOS_MCPP_CXX_STANDARD: builds the library and the tests with -std=gnu++<value>
#                               instead of ESP-IDF's default
cmake_minimum_required(VERSION 3.22)

get_filename_component(FREERTOS_MCPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
# the library comes in the documented way: as an extra component (its root CMakeLists.txt)
set(EXTRA_COMPONENT_DIRS "${FREERTOS_MCPP_ROOT}")
# only what the tests need
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# thread::join() and the exit signalling: TLS index 0 is the pthread component's,
# sdkconfig.defaults provides index 1
idf_build_set_property(COMPILE_DEFINITIONS "configTHREAD_EXIT_CONDITION_INDEX=1" APPEND)

project(freertos_mcpp_test)
