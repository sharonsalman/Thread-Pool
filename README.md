# 🧵 ThreadPool & WaitableQueue

## Overview
This project implements a **Thread Pool** with a **Thread‑Safe Priority Queue** (`WaitableQueue`) and a `FutureTask<T>` mechanism for returning values from tasks.  
It provides efficient synchronization, dynamic scalability, and explicit control over task scheduling and lifecycle.

All components live in the `ilrd` namespace and are intended for modular use in multi‑threaded frameworks (e.g., reactors, schedulers, async task systems).

---

## 🧩 Components

### 1) ThreadPool
A robust pool of worker threads that execute tasks concurrently with **priority‑based scheduling**.

**Key Features**
- **ITPTask interface** — abstract base for all executable tasks.  
- **FunctionTask** — wraps any `std::function<void()>`.  
- **FutureTask<T>** — runs a callable that returns `T`, with a *blocking* `GetResult()` guarded by a semaphore (details below).  
- **Priority scheduling** — tasks are stored in a **thread‑safe priority queue**  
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

**Worker Loop (high level)**
1) Pop highest‑priority task from the queue.  
2) Execute `Run()`.  
3) Repeat until stop signal.

Threads are tracked in an `unordered_map<thread::id, thread>` for precise control during resizing/destruction.

---

### 2) FutureTask<T> — Result‑Returning Tasks (Semaphore‑Guarded)
`FutureTask<T>` encapsulates a callable `std::function<T()>` and provides **synchronized result retrieval**.

**How it works**
- `Run()` executes the callable, stores the result in `m_result`, then **releases** a `std::binary_semaphore` initialized with count `0`.  
- `GetResult()` **acquires** the semaphore before returning `m_result`. This guarantees that `GetResult()`
  **cannot observe an uninitialized value** — it blocks until the result is ready.

**Implications**
- **Safety**: No need for extra condition variables or busy‑wait. The semaphore ensures *happens‑before* between `Run()` completion and `GetResult()` return.  
- **Usage discipline**: `GetResult()` is **single‑shot**. Because the semaphore is released once,
  **calling `GetResult()` more than once will block** on subsequent calls. Call exactly once per `FutureTask<T>` instance.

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
