
set(SHIM_SOURCES
    src/condition_variable.cpp
    src/cpu.cpp
    src/event_group.cpp
    src/mutex.cpp
    src/pend_call.cpp
    src/queue.cpp
    src/scheduler.cpp
    src/semaphore.cpp
    src/thread.cpp
    src/tick_timer.cpp
    src/timed_service.cpp
)

if (ESP_PLATFORM)
    # ESP-IDF specific component registration
    # https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/build-system.html#component-cmakelists-files
    idf_component_register(
        REQUIRES freertos
        INCLUDE_DIRS include
        SRCS ${SHIM_SOURCES}
    )
elseif (MCUX_SDK_PROJECT_NAME)
    # MCUXpresso SDK specific component registration
    if (CONFIG_FREERTOS_MCPP_SHIM)
        mcux_add_include(INCLUDES include)
        mcux_add_source(SOURCES ${SHIM_SOURCES})
        if (CONFIG_FREERTOS_MCPP_RUNTIME_STATS_TIMER)
            mcux_add_source(SOURCES src/helpers/runtime_stats_timer.c)
        endif()
        if (CONFIG_FREERTOS_MCPP_THREAD_RETURN OR CONFIG_FREERTOS_MCPP_RUNTIME_STATS_TIMER)
            # the generated FreeRTOSConfig_Gen.h names library functions, the kernel's
            # C sources need their declarations
            mcux_add_source(PREINCLUDE TRUE PREINCLUDE_TYPE c_include
                SOURCES mcux/freertos_mcpp_port.h)
        endif()
    endif()
else()
    # Generic CMake projects, e.g. STM32CubeMX generated ones, or with the upstream FreeRTOS-Kernel:
    #
    #   set(FREERTOS_MCPP_KERNEL_TARGET stm32cubemx)  # optional, defaults to freertos_kernel
    #   add_subdirectory(<path>/freertos-mcpp)
    #   target_link_libraries(<app> PRIVATE freertos-mcpp)
    #
    # The kernel target must provide the FreeRTOS include directories, the port headers
    # and FreeRTOSConfig.h. It may be an INTERFACE target with only these, if the project
    # builds the kernel sources itself.
    set(FREERTOS_MCPP_KERNEL_TARGET freertos_kernel CACHE STRING
        "CMake target providing the FreeRTOS headers and FreeRTOSConfig.h")
    option(FREERTOS_MCPP_RUNTIME_STATS_TIMER
        "Build the SysTick based runtime statistics timer (Cortex-M)" OFF)

    add_library(freertos-mcpp STATIC ${SHIM_SOURCES})
    add_library(freertos-mcpp::freertos-mcpp ALIAS freertos-mcpp)
    target_include_directories(freertos-mcpp PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
    target_link_libraries(freertos-mcpp PUBLIC ${FREERTOS_MCPP_KERNEL_TARGET})
    target_compile_features(freertos-mcpp PUBLIC cxx_std_14)

    # FreeRTOSConfig.h may make the kernel refer to these, and a kernel library comes
    # after this one on the link command line
    set(kernel_referenced_symbols vTaskExitHandler)
    if (FREERTOS_MCPP_RUNTIME_STATS_TIMER)
        target_sources(freertos-mcpp PRIVATE src/helpers/runtime_stats_timer.c)
        list(APPEND kernel_referenced_symbols GetRuntimeCounterValueFromISR)
    endif()
    foreach(symbol IN LISTS kernel_referenced_symbols)
        target_link_options(freertos-mcpp INTERFACE
            "$<$<CXX_COMPILER_ID:GNU,Clang>:LINKER:--undefined=${symbol}>")
    endforeach()
endif()
