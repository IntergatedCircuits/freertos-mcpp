# FreeRTOS Modern C++ Wrappers

[![License](http://img.shields.io/:license-mit-blue.svg?style=flat-square)](http://badges.mit-license.org)

**freertos-mcpp** is a C++ wrapper library that allows developers to use the ubiquitous [FreeRTOS][FreeRTOS] kernel
while simplifying its use by a new API that closely follows the C++ standard classes.

## Features

* No virtual classes, the wrapper classes accurately encapsulate the underlying data structures
* Promotes static allocation, optimizing RAM use and reducing heap fragmentation risks
* Public API closely matches the standard C++ thread support library
* The API selects the threading or interrupt service routine (xFromISR) FreeRTOS API calls by detecting ISR context

## Compatibility

* C++14 and above
* [ESP-IDF][ESP-IDF] platform supported (simply add it to `EXTRA_COMPONENT_DIRS`, or submodule it into `{project}/components`),
  every ESP-IDF release that Espressif supports from v5.5 on (currently v5.5, v6.0 and v6.1, see the
  [support policy](https://github.com/espressif/esp-idf/blob/master/SUPPORT_POLICY.md)),
  with single-core and SMP targets
* [MCUXpresso SDK][MCUXpresso] supported (as a west module, drop-in, see [mcux/Kconfig](./mcux/Kconfig))

## Porting

In general the library adheres to the FreeRTOS configuration flags,
so there's little integration work needed.
Certain features and functionality require specific configurations for `FreeRTOSConfig.h`,
see below:

```C
// required globally
#define configSUPPORT_STATIC_ALLOCATION         1
// the kernel provides the idle and timer task memory (FreeRTOS V11 and later),
// otherwise the application has to define vApplicationGetIdleTaskMemory()
// and vApplicationGetTimerTaskMemory()
#define configKERNEL_PROVIDED_STATIC_MEMORY     1

// optional, for freertos::make_thread()
#define configSUPPORT_DYNAMIC_ALLOCATION        1

// optional, to allow threads to end by returning from their function
// (otherwise they end with freertos::this_thread::terminate(), see the thread documentation)
    extern void vTaskExitHandler(void);
#define configTASK_RETURN_ADDRESS               vTaskExitHandler

// optional, for thread termination signalling, used by thread::join
// (and to report a static_thread that ended by itself as terminated)
// configNUM_THREAD_LOCAL_STORAGE_POINTERS must be higher than configTHREAD_EXIT_CONDITION_INDEX
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 1
#define configTHREAD_EXIT_CONDITION_INDEX       0

```

On ESP-IDF, `FreeRTOSConfig.h` belongs to the framework. Static allocation is already enabled,
and threads can't end by returning (ESP-IDF's ports don't use `configTASK_RETURN_ADDRESS`,
and their task wrapper aborts), so end them with `freertos::this_thread::terminate()`. For `thread::join`, define the exit condition index
for the whole build, in the project's `CMakeLists.txt` before `project()`, and leave
index 0 to the pthread component:

```cmake
idf_build_set_property(COMPILE_DEFINITIONS "configTHREAD_EXIT_CONDITION_INDEX=1" APPEND)
```

```ini
# sdkconfig.defaults
CONFIG_FREERTOS_THREAD_LOCAL_STORAGE_POINTERS=2
```

In addition to the C++ wrappers, `src/helpers/runtime_stats_timer.c` is an optional
zero-cost runtime statistics timer for Cortex-M architectures, which derives the counter
from SysTick (see the file for the `FreeRTOSConfig.h` settings it needs).


## Usage notes

Member functions are bound at compile time with the `freertos::member_function` tag,
both for thread entry points and for `pend_call`:

```C++
struct worker
{
    void run();
    void on_event(std::uint32_t event);
};
worker w;

// C++17 and above
freertos::static_thread<1024> t(w, freertos::member<&worker::run>);
freertos::pend_call(w, freertos::member<&worker::on_event>, 42);

// C++14
freertos::static_thread<1024> t14(w, freertos::member_function<decltype(&worker::run), &worker::run>{});
```

`freertos::forever` waits without a timeout. Its old name, `freertos::infinity`, is deprecated:
it clashes with the `infinity()` function that some C libraries' `<math.h>` declares
(e.g. picolibc in ESP-IDF v6), in code that has `using namespace freertos;`.

### Interrupt context

Methods documented as "Thread and ISR context callable" detect the context at runtime,
and call the `...FromISR` FreeRTOS API in an interrupt. In an interrupt:

* nothing can block, so a non-zero wait time fails a `configASSERT`;
* `event_group::set()` and `event_group::clear()` are deferred to the timer service thread
  (they need `configUSE_TIMERS`), so they take effect later, and return `false`
  if the timer service queue is full;
* `pend_call()` runs the function later in the timer service thread, and returns `false`
  if the timer service queue is full.

The other methods take effect immediately in both contexts.

## Testing

The host tests build the library against the FreeRTOS POSIX port, for each configuration in
[tests/host/configs](./tests/host/configs) and each supported C++ standard.
They check that every public header compiles on its own, and that every public class,
method and template overload compiles and links ([tests/compile](./tests/compile)),
with `-Wall -Wextra -Werror`. The [Unity](https://github.com/ThrowTheSwitch/Unity) test suite
in [tests/common](./tests/common) then runs on the scheduler, with interrupt context emulated
by a top priority thread.

```sh
# add -DFREERTOS_KERNEL_PATH=<path> and -DUNITY_PATH=<path> to use local copies
cmake -S tests -B build/tests -G Ninja
cmake --build build/tests
ctest --test-dir build/tests
```

The ESP-IDF test app in [tests/esp-idf](./tests/esp-idf) runs the same suite on the target,
with interrupt context from the `esp_timer` interrupt, and builds the header and instantiation checks
with the ESP-IDF toolchain. On `esp32` it also runs multi-core cases. CI runs it on
Espressif's QEMU for `esp32` and `esp32c3`, with every supported ESP-IDF release:

```sh
# in an ESP-IDF environment, e.g. the espressif/idf container image
idf.py -C tests/esp-idf -B $PWD/build/esp-idf/esp32 -DSDKCONFIG=$PWD/build/esp-idf/esp32/sdkconfig set-target esp32 build
python tests/esp-idf/run_qemu.py build/esp-idf/esp32
```

[FreeRTOS]: https://www.freertos.org/
[FreeRTOS-Kernel]: https://github.com/FreeRTOS/FreeRTOS-Kernel
[ESP-IDF]: https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/index.html
[MCUXpresso]: https://mcuxpresso.nxp.com/mcuxsdk/latest/html/introduction/README.html
