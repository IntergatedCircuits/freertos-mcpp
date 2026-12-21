// SPDX-License-Identifier: MIT
#include <cstring>
#include <new>
#include "freertos/mutex.hpp"
#include "freertos/scheduler.hpp"
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

namespace
{

struct probe
{
    binary_semaphore go;
    thread::id id = 0;
    bool ran = false;
};

void record_and_wait(probe* p)
{
    p->id = this_thread::get_id();
    p->ran = true;
    p->go.acquire();
    this_thread::terminate();
}

void record_and_end(probe* p)
{
    p->id = this_thread::get_id();
    p->ran = true;
    this_thread::terminate();
}

// R4: with configUSE_TRACE_FACILITY, every thread had id 0
void test_ids_are_unique()
{
    probe p1, p2;
    static_thread<TEST_STACK_SIZE> t1(&record_and_wait, &p1, thread::priority(2), "t1");
    static_thread<TEST_STACK_SIZE> t2(&record_and_wait, &p2, thread::priority(2), "t2");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p1.ran && p2.ran; }, milliseconds(100)));

    TEST_ASSERT_NOT_EQUAL(0, p1.id);
    TEST_ASSERT_NOT_EQUAL(0, p2.id);
    TEST_ASSERT_NOT_EQUAL(p1.id, p2.id);
    TEST_ASSERT_TRUE(p1.id == t1.get_id());
    TEST_ASSERT_TRUE(p2.id == t2.get_id());
    TEST_ASSERT_TRUE(this_thread::get_id() != t1.get_id());
    TEST_ASSERT_EQUAL_STRING("t1", t1.get_name());

    p1.go.release();
    p2.go.release();
    test_reap_threads();
}

// R28: a thread waiting for an event was reported as suspended
void test_states()
{
    probe p;
    static_thread<TEST_STACK_SIZE> t(&record_and_wait, &p, thread::priority(2), "t");
    TEST_ASSERT_EQUAL_INT(int(thread::state::ready), int(t.get_state()));
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t.get_state()));

    t.suspend();
    TEST_ASSERT_EQUAL_INT(int(thread::state::suspended), int(t.get_state()));
    // suspending cancels the wait, so resuming makes it ready
    t.resume();
    TEST_ASSERT_EQUAL_INT(int(thread::state::ready), int(t.get_state()));
    TEST_ASSERT_TRUE(thread::get_current()->get_state() == thread::state::running);

    p.go.release();
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_EQUAL_INT(int(ENDED), int(t.get_state()));
}

// R6: the object of a thread that ended by itself deleted the task a second time
// R30: a static_thread that ended by itself was left to the idle task's cleanup,
// which used the object's memory even after the object was destroyed
void test_destroy_after_self_termination()
{
    using thread_type = static_thread<TEST_STACK_SIZE>;
    alignas(thread_type) static unsigned char storage[sizeof(thread_type)];
    constexpr unsigned char FILL = 0xa5;

    probe p;
    const auto count = scheduler::get_threads_count();
    auto* t = ::new (storage) thread_type(&record_and_end, &p, thread::priority(2), "t");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return t->get_state() == ENDED; }, milliseconds(100)));

    // the ended thread stays in the kernel, the idle task doesn't clean it up
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_EQUAL_INT(int(ENDED), int(t->get_state()));
    TEST_ASSERT_EQUAL(count + 1, scheduler::get_threads_count());

    // the destructor deletes it right away, after which the kernel doesn't touch the memory
    t->~thread_type();
    TEST_ASSERT_EQUAL(count, scheduler::get_threads_count());
    std::memset(storage, FILL, sizeof(storage));
    this_thread::sleep_for(milliseconds(5));
    for (auto b : storage)
    {
        TEST_ASSERT_EQUAL_HEX8(FILL, b);
    }
}

void test_resume_ended_thread()
{
    probe p;
    static_thread<TEST_STACK_SIZE> t(&record_and_end, &p, thread::priority(2), "t");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return t.get_state() == ENDED; }, milliseconds(100)));

    p.ran = false;
    t.resume();
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_FALSE(p.ran);
    TEST_ASSERT_EQUAL_INT(int(ENDED), int(t.get_state()));
}

void test_destroy_running_thread()
{
    probe p;
    {
        static_thread<TEST_STACK_SIZE> t(&record_and_wait, &p, thread::priority(2), "t");
        TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));
    }
}

#ifdef configTHREAD_EXIT_CONDITION_INDEX

void sleep_and_end(probe* p)
{
    this_thread::sleep_for(milliseconds(20));
    p->ran = true;
    this_thread::terminate();
}

// R5: joining raced with the thread's exit, and joining a finished thread asserted
void test_join_running_thread()
{
    probe p;
    static_thread<TEST_STACK_SIZE> t(&sleep_and_end, &p, thread::priority(2), "t");
    TEST_ASSERT_TRUE(t.joinable());
    const auto start = tick_timer::now();
    t.join();
    TEST_ASSERT_TRUE(p.ran);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(20, (tick_timer::now() - start).count());
    TEST_ASSERT_FALSE(t.joinable());
    test_reap_threads();
}

void test_join_finished_thread()
{
    probe p;
    static_thread<TEST_STACK_SIZE> t(&record_and_end, &p, thread::priority(2), "t");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_FALSE(t.joinable());
    t.join();
    test_reap_threads();
}

void test_join_higher_priority_thread()
{
    probe p;
    static_thread<TEST_STACK_SIZE> t(&sleep_and_end, &p, thread::priority(TEST_RUNNER_PRIORITY + 1),
                                     "t");
    t.join();
    TEST_ASSERT_TRUE(p.ran);
    test_reap_threads();
}

#endif // configTHREAD_EXIT_CONDITION_INDEX

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)

void dynamic_entry(probe* p)
{
    p->ran = true;
    this_thread::terminate();
}

// R20: make_thread() asserted instead of returning nullptr
void test_make_thread()
{
    probe p;
    dynamic_thread* t =
        make_thread(&dynamic_entry, &p, TEST_STACK_SIZE, thread::priority(2), "dyn");
    TEST_ASSERT_NOT_NULL(t);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));

    TEST_ASSERT_NULL(make_thread(&dynamic_entry, &p, SIZE_MAX / 2));
}

#endif // (configSUPPORT_DYNAMIC_ALLOCATION == 1)

#if (configUSE_MUTEXES == 1) && (INCLUDE_xSemaphoreGetMutexHolder == 1)

void lock_and_wait(mutex* m)
{
    m->lock();
    this_thread::sleep_for(milliseconds(10));
    m->unlock();
    this_thread::terminate();
}

// R11: the owner check in unlock() dereferenced a null pointer, and with R4 checked nothing
void test_mutex_owner()
{
    mutex m;
    TEST_ASSERT_NULL(m.get_locking_thread());
    m.lock();
    TEST_ASSERT_EQUAL_PTR(thread::get_current(), m.get_locking_thread());
    m.unlock();

    static_thread<TEST_STACK_SIZE> t(&lock_and_wait, &m, thread::priority(2), "t");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_PTR(static_cast<thread*>(&t), m.get_locking_thread());
    TEST_ASSERT_FALSE(m.try_lock());
    TEST_ASSERT_TRUE(m.try_lock_for(milliseconds(50)));
    m.unlock();
    test_reap_threads();
}

#endif // (configUSE_MUTEXES == 1) && (INCLUDE_xSemaphoreGetMutexHolder == 1)

void test_priority_roundtrip()
{
    thread* self = thread::get_current();
    const thread::priority original = self->get_priority();
    TEST_ASSERT_TRUE(original == TEST_RUNNER_PRIORITY);
    self->set_priority(original - 1);
    TEST_ASSERT_TRUE(self->get_priority() == original - 1);
    self->set_priority(original);
    TEST_ASSERT_TRUE(self->get_priority() == original);
}

#if (configUSE_TASK_NOTIFICATIONS == 1)

// R29: the previous value is reported to the caller, not stored in the shared notifier
void test_notifier_reports_previous_value()
{
    thread::notifier n; // the runner itself
    (void)n.reset_value();
    (void)n.cancel_signal();

    thread::notify_value previous = 99;
    n.set_value(5, &previous);
    TEST_ASSERT_EQUAL_UINT32(0, previous);
    n.increment(&previous);
    TEST_ASSERT_EQUAL_UINT32(5, previous);
    n.set_flags(0x10, &previous);
    TEST_ASSERT_EQUAL_UINT32(6, previous);
    // a notification is pending, so the value isn't overwritten
    TEST_ASSERT_FALSE(n.try_set_value(1, &previous));
    TEST_ASSERT_EQUAL_UINT32(0x16, previous);

    auto from_isr = [&n, &previous]()
    {
        n.increment(&previous);
    };
    test_isr_run(from_isr);
    TEST_ASSERT_EQUAL_UINT32(0x16, previous);

    TEST_ASSERT_EQUAL_UINT32(0x17, n.clear_flags(0x10));
    TEST_ASSERT_EQUAL_UINT32(0x07, n.reset_value());
    TEST_ASSERT_TRUE(n.cancel_signal());
    TEST_ASSERT_TRUE(n.try_set_value(3));
    TEST_ASSERT_EQUAL_UINT32(3, n.get_value());

    (void)n.reset_value();
    (void)n.cancel_signal();
}

#endif // (configUSE_TASK_NOTIFICATIONS == 1)
#if TEST_THREAD_RETURN

void record_and_return(probe* p)
{
    p->id = this_thread::get_id();
    p->ran = true;
}

// R30: a thread that returns from its function ends through vTaskExitHandler
void test_return_from_function()
{
    probe p;
    const auto count = scheduler::get_threads_count();
    {
        static_thread<TEST_STACK_SIZE> t(&record_and_return, &p, thread::priority(2), "t");
        TEST_ASSERT_TRUE(
            test_wait_for([&]() { return t.get_state() == ENDED; }, milliseconds(100)));
        TEST_ASSERT_TRUE(p.ran);
        TEST_ASSERT_TRUE(p.id == t.get_id());
        // like after this_thread::terminate(), the object deletes it
        this_thread::sleep_for(milliseconds(5));
        TEST_ASSERT_EQUAL_INT(int(ENDED), int(t.get_state()));
        TEST_ASSERT_EQUAL(count + 1, scheduler::get_threads_count());
        // resuming doesn't run the function again
        p.ran = false;
        t.resume();
        this_thread::sleep_for(milliseconds(5));
        TEST_ASSERT_FALSE(p.ran);
        TEST_ASSERT_EQUAL_INT(int(ENDED), int(t.get_state()));
    }
    TEST_ASSERT_EQUAL(count, scheduler::get_threads_count());
}

struct returning_object
{
    probe* p;
    void run() { record_and_return(p); }
};

void test_member_function_returns()
{
    probe p;
    returning_object obj{&p};
    static_thread<TEST_STACK_SIZE> t(
        obj, member_function<decltype(&returning_object::run), &returning_object::run>{},
        thread::priority(2), "member");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return t.get_state() == ENDED; }, milliseconds(100)));
    TEST_ASSERT_TRUE(p.ran);
}

#ifdef configTHREAD_EXIT_CONDITION_INDEX

void sleep_and_return(probe* p)
{
    this_thread::sleep_for(milliseconds(20));
    p->ran = true;
}

void test_join_returning_thread()
{
    probe p;
    static_thread<TEST_STACK_SIZE> t(&sleep_and_return, &p, thread::priority(2), "t");
    const auto start = tick_timer::now();
    t.join();
    TEST_ASSERT_TRUE(p.ran);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(20, (tick_timer::now() - start).count());
    TEST_ASSERT_FALSE(t.joinable());
    test_reap_threads();
    TEST_ASSERT_EQUAL_INT(int(thread::state::terminated), int(t.get_state()));
}

#endif // configTHREAD_EXIT_CONDITION_INDEX

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)

// the idle task frees a dynamic thread that returned
void test_dynamic_thread_returns()
{
    probe p;
    const auto count = scheduler::get_threads_count();
    dynamic_thread* t =
        make_thread(&record_and_return, &p, TEST_STACK_SIZE, thread::priority(2), "dyn");
    TEST_ASSERT_NOT_NULL(t);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));
    TEST_ASSERT_TRUE(test_wait_for([&]() { return scheduler::get_threads_count() == count; },
                                   milliseconds(100)));
}

#endif // (configSUPPORT_DYNAMIC_ALLOCATION == 1)

#endif // TEST_THREAD_RETURN
} // namespace

TEST_GROUP(thread)
{
    RUN_TEST(test_ids_are_unique);
    RUN_TEST(test_states);
    RUN_TEST(test_destroy_after_self_termination);
    RUN_TEST(test_resume_ended_thread);
    RUN_TEST(test_destroy_running_thread);
#ifdef configTHREAD_EXIT_CONDITION_INDEX
    RUN_TEST(test_join_running_thread);
    RUN_TEST(test_join_finished_thread);
    RUN_TEST(test_join_higher_priority_thread);
#endif
#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
    RUN_TEST(test_make_thread);
#endif
#if (configUSE_MUTEXES == 1) && (INCLUDE_xSemaphoreGetMutexHolder == 1)
    RUN_TEST(test_mutex_owner);
#endif
    RUN_TEST(test_priority_roundtrip);
#if (configUSE_TASK_NOTIFICATIONS == 1)
    RUN_TEST(test_notifier_reports_previous_value);
#endif
#if TEST_THREAD_RETURN
    RUN_TEST(test_return_from_function);
    RUN_TEST(test_member_function_returns);
#ifdef configTHREAD_EXIT_CONDITION_INDEX
    RUN_TEST(test_join_returning_thread);
#endif
#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
    RUN_TEST(test_dynamic_thread_returns);
#endif
#endif
}
