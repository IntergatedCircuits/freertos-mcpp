# SPDX-License-Identifier: MIT
# MCUXpresso SDK build check, 'default' variant (see ../build_check.cmake)
cmake_minimum_required(VERSION 3.22.0)

set(FREERTOS_MCPP_CXX_STANDARD 14 CACHE STRING "C++ standard to build with")
set(CMAKE_CXX_STANDARD ${FREERTOS_MCPP_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(WEST ON) # look up the MCUX modules (this library) in the west workspace

include("${SdkRootDirPath}/cmake/extension/mcux.cmake")
project(freertos-mcpp-mcux-default LANGUAGES ASM C CXX)
include("${SdkRootDirPath}/CMakeLists.txt")

include("${CMAKE_CURRENT_LIST_DIR}/../build_check.cmake")
