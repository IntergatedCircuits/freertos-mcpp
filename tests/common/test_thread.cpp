// SPDX-License-Identifier: MIT
#include "freertos/mutex.hpp"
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
    TEST_ASSERT_EQUAL_INT(int(thread::state::terminated), int(t.get_state()));
    test_reap_threads();
}

// R6: the object of a thread that ended by itself deleted the task a second time
void test_destroy_after_self_termination()
{
    probe p;
    {
        static_thread<TEST_STACK_SIZE> t(&record_and_end, &p, thread::priority(2), "t");
        TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));
        test_reap_threads();
    }
    // tearDown() checks that the thread count is back to where it was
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
    thread* t = make_thread(&dynamic_entry, &p, TEST_STACK_SIZE, thread::priority(2), "dyn");
    TEST_ASSERT_NOT_NULL(t);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p.ran; }, milliseconds(100)));

    TEST_ASSERT_NULL(make_thread(&dynamic_entry, &p, SIZE_MAX / 2));
}

#endif // (configSUPPORT_DYNAMIC_ALLOCATION == 1)

#if (configUSE_MUTEXES == 1)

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

#endif // (configUSE_MUTEXES == 1)
} // namespace

TEST_GROUP(thread)
{
    RUN_TEST(test_ids_are_unique);
    RUN_TEST(test_states);
    RUN_TEST(test_destroy_after_self_termination);
    RUN_TEST(test_destroy_running_thread);
#ifdef configTHREAD_EXIT_CONDITION_INDEX
    RUN_TEST(test_join_running_thread);
    RUN_TEST(test_join_finished_thread);
    RUN_TEST(test_join_higher_priority_thread);
#endif
#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
    RUN_TEST(test_make_thread);
#endif
#if (configUSE_MUTEXES == 1)
    RUN_TEST(test_mutex_owner);
#endif
}
