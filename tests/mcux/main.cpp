// SPDX-License-Identifier: MIT
// Link check: starts a thread on the scheduler, so the kernel, the port and the library
// are all in the image, and their references must resolve. Nothing is run.
#include "freertos/scheduler.hpp"
#include "freertos/thread.hpp"

namespace
{
void run(void*)
{
    for (;;)
    {
        freertos::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

freertos::static_thread<configMINIMAL_STACK_SIZE * 2> worker(&run, nullptr);
} // namespace

int main()
{
    freertos::scheduler::start();
    for (;;)
    {
    }
}
