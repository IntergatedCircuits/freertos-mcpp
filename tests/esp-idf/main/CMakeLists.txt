# SPDX-License-Identifier: MIT
get_filename_component(tests_dir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(srcs platform_esp_idf.cpp "${tests_dir}/compile/instantiate.cpp")
file(GLOB common_srcs "${tests_dir}/common/*.cpp")
list(APPEND srcs ${common_srcs})
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    # one translation unit per public header, which includes only that header
    include("${tests_dir}/compile/header_check.cmake")
    freertos_mcpp_header_check_sources(header_check_srcs "${CMAKE_CURRENT_BINARY_DIR}/header_check")
    list(APPEND srcs ${header_check_srcs})
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "${tests_dir}/common"
    PRIV_REQUIRES freertos-mcpp unity esp_timer
    # the test groups register themselves from static objects, which nothing references
    WHOLE_ARCHIVE
)

idf_component_get_property(mcpp_lib freertos-mcpp COMPONENT_LIB)
set(warning_flags -Wall -Wextra -Werror)
target_compile_options(${COMPONENT_LIB} PRIVATE ${warning_flags})
target_compile_options(${mcpp_lib} PRIVATE ${warning_flags})
if(FREERTOS_MCPP_CXX_STANDARD)
    # added after ESP-IDF's own -std option, so this one takes effect
    foreach(lib ${COMPONENT_LIB} ${mcpp_lib})
        target_compile_options(${lib} PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++${FREERTOS_MCPP_CXX_STANDARD}>)
    endforeach()
endif()

# pins the threads the tests create to a core (platform_esp_idf.cpp)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=xTaskCreateStaticPinnedToCore"
    "-Wl,--wrap=xTaskCreatePinnedToCore"
)
