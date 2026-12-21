// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_TIMED_SERVICE_HPP
#define FREERTOS_MCPP_TIMED_SERVICE_HPP

#include "freertos/tick_timer.hpp"

struct tmrTimerControl;

namespace freertos
{
class thread;

#if (configUSE_TIMERS == 1)

class timed_service final : protected ::StaticTimer_t
{
  public:
    // kernel objects are neither copyable nor movable
    timed_service(const timed_service&) = delete;
    timed_service& operator=(const timed_service&) = delete;
    timed_service(timed_service&&) = delete;
    timed_service& operator=(timed_service&&) = delete;

    using function = void (*)(timed_service*);

    ~timed_service();

    MCPP_NODISCARD bool is_active() const;

    bool start(tick_timer::duration waittime = tick_timer::duration(0));
    bool stop(tick_timer::duration waittime = tick_timer::duration(0));
    bool reset(tick_timer::duration waittime = tick_timer::duration(0));

    MCPP_NODISCARD bool is_reloading() const;
    void set_reloading(bool reloading);

    MCPP_NODISCARD tick_timer::duration get_period() const;
    bool set_period(tick_timer::duration new_period,
                    tick_timer::duration waittime = tick_timer::duration(0));

    MCPP_NODISCARD void* get_owner() const;
    void set_owner(void* owner);

    MCPP_NODISCARD tick_timer::time_point get_trigger_time() const;

    MCPP_NODISCARD const char* get_name() const;

    timed_service(function func, void* owner, tick_timer::duration period, bool reloading,
                  const char* name = DEFAULT_NAME);

  private:
    static constexpr const char* DEFAULT_NAME = "anonym";

    ::tmrTimerControl* handle() const
    {
        return reinterpret_cast<::tmrTimerControl*>(const_cast<timed_service*>(this));
    }

    static thread* get_service_thread();
};

#endif // (configUSE_TIMERS == 1)
} // namespace freertos

#endif // FREERTOS_MCPP_TIMED_SERVICE_HPP
