// SPDX-License-Identifier: MIT
#include <mutex>
#include "freertos/mutex.hpp"
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

#if (configUSE_MUTEXES == 1)

namespace
{
struct shared
{
    mutex m;
    bool inside = false;
    bool overlap = false;
    unsigned count = 0;
    unsigned done = 0;
};

constexpr unsigned ITERATIONS = 10;

void lock_and_count(shared* s)
{
    for (unsigned i = 0; i < ITERATIONS; ++i)
    {
        std::lock_guard<mutex> lock(s->m);
        s->overlap = s->overlap || s->inside;
        s->inside = true;
        // blocking while holding it lets the other thread try to lock it
        this_thread::sleep_for(milliseconds(1));
        ++s->count;
        s->inside = false;
    }
    ++s->done;
    this_thread::terminate();
}

void test_exclusion()
{
    shared s;
    static_thread<TEST_STACK_SIZE> t1(&lock_and_count, &s, thread::priority(2), "t1");
    static_thread<TEST_STACK_SIZE> t2(&lock_and_count, &s, thread::priority(2), "t2");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return s.done == 2; }, milliseconds(500)));
    TEST_ASSERT_FALSE(s.overlap);
    TEST_ASSERT_EQUAL(2 * ITERATIONS, s.count);
    TEST_ASSERT_TRUE(s.m.try_lock());
    s.m.unlock();
}

struct holder_state
{
    mutex m;
    binary_semaphore go;
    bool locked = false;
    bool done = false;
    thread::priority before_unlock{};
    thread::priority after_unlock{};
};

void hold_until_go(holder_state* s)
{
    s->m.lock();
    s->locked = true;
    s->go.acquire();
    s->before_unlock = thread::get_current()->get_priority();
    s->m.unlock();
    s->after_unlock = thread::get_current()->get_priority();
    s->done = true;
    this_thread::terminate();
}

struct contender_state
{
    mutex* m;
    bool locked = false;
};

void lock_once(contender_state* c)
{
    c->m->lock();
    c->locked = true;
    c->m->unlock();
    this_thread::terminate();
}

// a low-priority holder gets the priority of the thread waiting for the mutex,
// until it unlocks it, or the waiter times out
void test_priority_inheritance()
{
    holder_state s;
    static_thread<TEST_STACK_SIZE> holder(&hold_until_go, &s, thread::priority(1), "holder");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return s.locked; }, milliseconds(100)));
    TEST_ASSERT_EQUAL_UINT(1, holder.get_priority().value());

    // the runner times out: the holder's priority is restored
    TEST_ASSERT_FALSE(s.m.try_lock_for(milliseconds(5)));
    TEST_ASSERT_EQUAL_UINT(1, holder.get_priority().value());

    contender_state c{&s.m};
    static_thread<TEST_STACK_SIZE> contender(&lock_once, &c, thread::priority(3), "contender");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(contender.get_state()));
    TEST_ASSERT_EQUAL_UINT(3, holder.get_priority().value());

    s.go.release();
    TEST_ASSERT_TRUE(test_wait_for([&]() { return s.done && c.locked; }, milliseconds(100)));
    TEST_ASSERT_EQUAL_UINT(3, s.before_unlock.value());
    TEST_ASSERT_EQUAL_UINT(1, s.after_unlock.value());
}

// mutex is Lockable and TimedLockable
void test_std_locks()
{
    mutex m;
    {
        std::unique_lock<mutex> lock(m, std::try_to_lock);
        TEST_ASSERT_TRUE(lock.owns_lock());
        TEST_ASSERT_FALSE(m.try_lock_until(tick_timer::now() + milliseconds(2)));
        lock.unlock();
        TEST_ASSERT_TRUE(lock.try_lock_for(milliseconds(2)));
    }
    {
        std::lock_guard<mutex> guard(m);
        std::unique_lock<mutex> lock(m, milliseconds(2));
        TEST_ASSERT_FALSE(lock.owns_lock());
    }
    std::unique_lock<mutex> lock(m, tick_timer::now() + milliseconds(2));
    TEST_ASSERT_TRUE(lock.owns_lock());
}

#if (configUSE_RECURSIVE_MUTEXES == 1)

struct probe
{
    recursive_mutex* m;
    bool locked = false;
    bool done = false;
};

void try_lock_once(probe* p)
{
    p->locked = p->m->try_lock();
    if (p->locked)
    {
        p->m->unlock();
    }
    p->done = true;
    this_thread::terminate();
}

bool lockable_by_other_thread(recursive_mutex& m)
{
    probe p{&m};
    static_thread<TEST_STACK_SIZE> t(&try_lock_once, &p, thread::priority(2), "probe");
    TEST_ASSERT_TRUE(test_wait_for([&]() { return p.done; }, milliseconds(100)));
    return p.locked;
}

// the mutex is unlocked when the lock count gets back to zero
void test_recursive_lock_depth()
{
    recursive_mutex m;
    m.lock();
    TEST_ASSERT_TRUE(m.try_lock());
    TEST_ASSERT_TRUE(m.try_lock_for(milliseconds(1)));
    TEST_ASSERT_TRUE(m.try_lock_until(tick_timer::now() + milliseconds(1)));
#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    TEST_ASSERT_EQUAL_PTR(thread::get_current(), m.get_locking_thread());
#endif
    TEST_ASSERT_FALSE(lockable_by_other_thread(m));

    for (int depth = 4; depth > 1; --depth)
    {
        m.unlock();
        TEST_ASSERT_FALSE(lockable_by_other_thread(m));
    }
    m.unlock();
#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    TEST_ASSERT_NULL(m.get_locking_thread());
#endif
    TEST_ASSERT_TRUE(lockable_by_other_thread(m));

    {
        std::lock_guard<recursive_mutex> outer(m);
        std::unique_lock<recursive_mutex> inner(m, milliseconds(1));
        TEST_ASSERT_TRUE(inner.owns_lock());
        TEST_ASSERT_FALSE(lockable_by_other_thread(m));
    }
    TEST_ASSERT_TRUE(lockable_by_other_thread(m));
}

#endif // (configUSE_RECURSIVE_MUTEXES == 1)
} // namespace

TEST_GROUP(mutex)
{
    RUN_TEST(test_exclusion);
    RUN_TEST(test_priority_inheritance);
    RUN_TEST(test_std_locks);
#if (configUSE_RECURSIVE_MUTEXES == 1)
    RUN_TEST(test_recursive_lock_depth);
#endif
}

#endif // (configUSE_MUTEXES == 1)
