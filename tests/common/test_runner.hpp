// SPDX-License-Identifier: MIT
// Test groups register themselves, so the runner needs no list of them.
#ifndef FREERTOS_MCPP_TEST_RUNNER_HPP
#define FREERTOS_MCPP_TEST_RUNNER_HPP

#include "freertos/scheduler.hpp"

/// @brief  The scheduler's state when the runner thread was created (test_main.cpp):
///         before the scheduler started, except on platforms that start it themselves.
extern freertos::scheduler::state test_scheduler_state_at_init;

class test_group
{
  public:
    using function = void (*)();

    test_group(function run) : run_(run), next_(nullptr)
    {
        test_group** link = &head();
        while (*link != nullptr)
        {
            link = &(*link)->next_;
        }
        *link = this;
    }

    static const test_group* first() { return head(); }
    const test_group* next() const { return next_; }
    void run() const { run_(); }

  private:
    function run_;
    test_group* next_;

    static test_group*& head()
    {
        static test_group* list = nullptr;
        return list;
    }
};

/// @brief  Defines a test group: a function that calls RUN_TEST for each case.
#define TEST_GROUP(name)                                                                           \
    static void name##_cases();                                                                    \
    static void name##_group()                                                                     \
    {                                                                                              \
        Unity.TestFile = __FILE__;                                                                 \
        name##_cases();                                                                            \
    }                                                                                              \
    static const test_group name##_registration{&name##_group};                                    \
    static void name##_cases()

#endif // FREERTOS_MCPP_TEST_RUNNER_HPP
