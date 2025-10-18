# 🧵 ThreadPool & WaitableQueue

## Overview
This project implements a **Thread Pool** with a **Thread‑Safe Priority Queue** (`WaitableQueue`) and a `FutureTask<T>` mechanism for returning values from tasks.  
It provides efficient synchronization, **priority‑based scheduling**, dynamic scalability, and explicit control over the worker lifecycle.

All components live in the `ilrd` namespace and are intended for modular use in multi‑threaded frameworks (e.g., reactors, schedulers, async task systems).

---

## 🧩 Components

### 1) ThreadPool
A robust pool of worker threads that execute tasks concurrently with **priority‑based scheduling**.

**Default thread count**
- By default, the pool launches **`std::thread::hardware_concurrency()`** workers (you can pass a specific number to the constructor).

**Key Features**
- **ITPTask interface** — abstract base for all executable tasks.  
- **FunctionTask** — wraps any `std::function<void()>`.  
- **FutureTask<T>** — runs a callable that returns `T`; `GetResult()` is **semaphore‑guarded** (blocks until the result is ready).  
- **Priority scheduling** — tasks live in a **thread‑safe priority queue**  
  (`WaitableQueue<PrioritizedTask, PriorityQueue<PrioritizedTask>>`), ensuring higher‑priority tasks run first.  
- **Dynamic scaling** — add/remove threads at runtime via `SetNumberOfThreads()`.  
- **Pause/Resume** — suspend and resume workers safely.  
- **Graceful shutdown** — deterministic termination and join of worker threads.

**Public API (excerpt)**
```cpp
ThreadPool(size_t numThreads = std::thread::hardware_concurrency());
void AddTask(std::shared_ptr<ITPTask> task, Priority_t priority = LOW);
void SetNumberOfThreads(size_t new_thread_num);
void Pause();
void Resume() noexcept;
```

**Priority Levels**
```cpp
enum Priority_t { PRIVATE = 0, HIGH = 1, MEDIUM = 2, LOW = 3 };
// Lower enum value => higher priority (PRIVATE is the highest).
```

**How priority is enforced**
- Internally, `PrioritizedTask` defines `operator<` such that tasks with **smaller enum values are considered “greater priority”**.  
- The pool stores tasks in a `WaitableQueue` that wraps a `PriorityQueue` (adapter over `std::priority_queue`), ensuring that `front()` always refers to the **highest‑priority** task.  
- `PRIVATE` is reserved for **control tasks** (e.g., coordinated pause / destroy).

**Worker Loop (high level)**
1) Pop the **highest‑priority** task from the queue.  
2) Execute `Run()`.  
3) Repeat until a stop signal is received.

**Dynamic scaling (how SetNumberOfThreads works)**
- **Increase**: spawns new `std::thread` instances, each running `ThreadFunc()` and joining the worker map.  
- **Decrease**: enqueues **`PRIVATE` control tasks** that cause specific workers to exit; the destructor joins them deterministically.  
- The pool keeps an `unordered_map<thread::id, thread>` so each removed worker is **joined by ID** once it acknowledges its control task.

---

### 2) FutureTask<T> - Result‑Returning Tasks (Semaphore‑Guarded)
`FutureTask<T>` encapsulates a callable `std::function<T()>` and provides **synchronized result retrieval**.

**How it works**
- `Run()` executes the callable, stores the result in `m_result`, then **releases** a `std::binary_semaphore` initialized with count `0`.  
- `GetResult()` **acquires** the semaphore before returning `m_result`. This guarantees `GetResult()` **cannot observe an uninitialized value** — it blocks until the result is ready.

**Implications**
- **Safety**: No extra condition variables or busy‑wait. The semaphore ensures a strong *happens‑before* between `Run()` completion and `GetResult()` return.  
- **Usage discipline**: `GetResult()` is **single‑shot** (subsequent calls will block). Call exactly once per `FutureTask<T>` instance.

**API (excerpt)**
```cpp
template<typename T>
class FutureTask : public ITPTask {
public:
    explicit FutureTask(std::function<T()> func);
    void Run() override;      // executes func, stores result, releases the semaphore
    T GetResult() const;      // blocks until Run() completed, then returns result
};
```

**Example**
```cpp
auto ft = std::make_shared<ilrd::ThreadPool::FutureTask<int>>(
    [](){ return 42; }
);
pool.AddTask(ft, ilrd::ThreadPool::HIGH);

int answer = ft->GetResult(); // blocks until 42 is ready
```

---

### 3) WaitableQueue — Thread‑Safe (Priority‑Capable) Queue
A **blocking**, **thread‑safe** queue template that supports both FIFO (`std::queue`) and **priority‑based** (`PriorityQueue<T>`) policies.

**Features**
- Thread safety via `std::timed_mutex` + `std::condition_variable_any`.  
- Blocking `Pop()` and timeout‑aware `Pop(ret, milliseconds)`.  
- `PriorityQueue<T>` wrapper exposes `front()` (internally `top()`) to match the queue interface.  
- `IsEmpty()` is a non‑blocking snapshot (do not use for synchronization decisions).

**Template (excerpt)**
```cpp
template <typename T, typename Q = std::queue<T>>
class WaitableQueue {
public:
    void Push(const T& item);
    void Pop(T& ret);
    void Pop(T& ret, size_t milliseconds_timeout);
    bool IsEmpty() const;
};
```

**Priority variant in ThreadPool**
```cpp
WaitableQueue<PrioritizedTask, PriorityQueue<PrioritizedTask>> m_queue;
```

---

## ⚙️ Why Priority Helps (in practice)
- **Latency‑sensitive tasks** (e.g., control signals, timers) can preempt backlog by submitting them with `HIGH` or `PRIVATE`.  
- **Throughput work** (bulk jobs) can run as `MEDIUM`/`LOW` without starving time‑critical paths.  
- Internal operations like **Pause/Destroy** use `PRIVATE` so control always wins over regular work.

---

## 🧱 Project Structure
```
📂 src/
 ├── thread_pool.hpp
 ├── thread_pool.cpp
 └── waitable_queue.hpp
```

---

## 🧰 Build Instructions
Using **g++**:
```bash
g++ -std=c++20 -pthread thread_pool.cpp -o thread_pool_test
```
Integrate the headers and sources into your build system as needed.

---

## ⚙️ Usage Examples

**Prioritized fire‑and‑forget**
```cpp
auto hi = std::make_shared<ilrd::ThreadPool::FunctionTask>(
    [](){ /* do important work */ }
);
pool.AddTask(hi, ilrd::ThreadPool::HIGH);
```

**Return a value with FutureTask<T>**
```cpp
auto ft = std::make_shared<ilrd::ThreadPool::FutureTask<std::string>>(
    [](){ return std::string("ready"); }
);
pool.AddTask(ft, ilrd::ThreadPool::MEDIUM);

std::string s = ft->GetResult(); // blocks until "ready" is produced
```

**Resize at runtime**
```cpp
pool.SetNumberOfThreads(8);  // scale up
// ... workload spike handled ...
pool.SetNumberOfThreads(3);  // scale down (safe, coordinated exits)
```

---

## 🧮 Thread Lifecycle
| Action | Method | Description |
|:--|:--|:--|
| Start pool | `ThreadPool()` | Launch worker threads |
| Add task | `AddTask()` | Submit prioritized task |
| Resize | `SetNumberOfThreads()` | Add/remove workers dynamically |
| Pause | `Pause()` | Suspend workers (with internal semaphore rendezvous) |
| Resume | `Resume()` | Wake all paused workers |
| Shutdown | `~ThreadPool()` | Graceful termination & join |

---

## 🧠 Design Notes
- **Semaphore‑guarded FutureTask<T>** ensures `GetResult()` cannot race ahead of result production.  
- **Thread‑local stop flag** (`m_is_running`) for per‑thread lifecycle control.  
- Combines **counting/binary semaphores** with **condition variables** for precise pause/resume.  
- **No‑copy semantics** for safety; exception‑safe destructor paths.  
- Scales to multiple producers/consumers with priority scheduling guarantees.

---

## 📜 License
Developed as part of the **Infinity Labs RD168/169** Advanced C++ Program.  
Free for educational and demonstration use.
