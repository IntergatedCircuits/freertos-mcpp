# Changelog

## Unreleased

### Breaking changes

- **`message_queue<T, N>` is now `message_queue_instance<T, N>`.** The message queue
  classes follow the naming shared with zephyrrtos-mcpp and threadx-mcpp:
  `message_queue_instance<T, N>` owns the storage for `N` elements, and `message_queue<T>`
  is the capacity-independent interface (it was `imessage_queue<T>`). The old name now means
  the interface, so it can't be a deprecated alias: existing declarations fail to compile
  until they are renamed.

  ```cpp
  freertos::message_queue<int, 8> samples;          // before
  freertos::message_queue_instance<int, 8> samples; // now
  ```

- **The one-argument `push_front(value)` now waits.** It used to try without waiting and
  return `bool`. It now waits until there is space and returns `void`, like `push(value)`.
  A call whose result was discarded with a cast, `(void)q.push_front(v)`, still compiles,
  but now blocks while the queue is full. Use `try_push_front(v)` to keep the old behavior.

- Leaf classes are `final`: `mutex`, `recursive_mutex`, `counting_semaphore`,
  `binary_semaphore`, `event_group`, `events`, `message_queue_instance`, `static_thread`,
  `dynamic_thread`, `thread::priority`, `thread::notifier`, `timed_service`,
  `condition_variable_any`, `scheduler` and the `critical_section` classes.

- The constructors of `counting_semaphore`, `binary_semaphore` and `thread::notifier` are
  `explicit`: copy-initialization such as `freertos::binary_semaphore s = {};` no longer
  compiles, write `freertos::binary_semaphore s;` or `freertos::binary_semaphore s{0};`.

### Deprecated

These names still compile, with a deprecation warning, and are removed in the next major
version:

| Deprecated | Use instead |
|---|---|
| `imessage_queue<T>`, `ishallow_copy_queue<T>` | `message_queue<T>` |
| `shallow_copy_queue<T, N>` | `message_queue_instance<T, N>` |
| `push_back(value, waittime)` | `try_push(value)`, `try_push_for(value, rel_time)` or `push(value)` |
| `push_front(value, waittime)` | `try_push_front(value)`, `try_push_front_for(value, rel_time)` or `push_front(value)` |
| `peek_front(&value, waittime)` | `try_peek()` or `try_peek_for(rel_time)` |
| `pop_front(&value, waittime)` | `try_pop()`, `try_pop_for(rel_time)` or `pop()` |
| `reset()` | `clear()` |
| `available()` | `free_space()` |
| `infinity` | `forever` |

### Fixed

- On FreeRTOS kernels before V11 (such as ESP-IDF's V10.5.1), `queue::max_size()` reads the
  kernel's private copy of the queue length. The queue constructor now checks with
  `configASSERT` that the copy is where `max_size()` expects it.
