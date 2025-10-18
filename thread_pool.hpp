#ifndef IRLD_RD168_169_THREAD_POOL_HPP
#define IRLD_RD168_169_THREAD_POOL_HPP

#include <unordered_map>
#include <functional>
#include <memory>
#include <cstddef>
#include <thread>


#include "waitable_queue.hpp"

namespace ilrd
{
    
    class ThreadPool
    {
    
    public:
    explicit ThreadPool(size_t numThreads = std::thread::hardware_concurrency());
    ~ThreadPool() noexcept;
    ThreadPool(const ThreadPool& other) = delete;
    ThreadPool& operator=(const ThreadPool& other) = delete;

    class ITPTask
    {
        public:
        virtual void Run() = 0;
        virtual ~ITPTask();
    };
    
    class FunctionTask : public ITPTask
    {
        public:
        FunctionTask(std::function<void()> task);
        FunctionTask() = default;
        ~FunctionTask() = default;
        FunctionTask(const FunctionTask&) = default;
        FunctionTask& operator=(const FunctionTask&) = default;

        void Run() override;
        
        private:
        std::function<void()> m_task;
    };
    
    template<typename RET_VAL>
    class FutureTask : public ITPTask
    {
        public:
        FutureTask() = default;
        ~FutureTask() = default;
        FutureTask(const FutureTask&) = delete;
        FutureTask& operator=(const FutureTask&) = delete;
        FutureTask(std::function<RET_VAL()> func);

        virtual RET_VAL GetResult() const;
        virtual void Run() override;
        
        private:
        std::function<RET_VAL()> m_func;
        RET_VAL m_result;
        mutable std::binary_semaphore m_sem;
    };
    
    typedef enum
    {
        PRIVATE = 0,
        HIGH = 1,
        MEDIUM = 2,
        LOW = 3
    }Priority_t;

    void AddTask(std::shared_ptr<ITPTask> sharedp, Priority_t priority = LOW);
    void SetNumberOfThreads(size_t new_thread_num);
    
    void Pause();
    void Resume() noexcept;
    
    private:
    struct PrioritizedTask
    {
        PrioritizedTask();
        ~PrioritizedTask() = default;
        PrioritizedTask(std::shared_ptr<ITPTask>task, Priority_t priority);
        PrioritizedTask& operator=(const PrioritizedTask&) = default;
        PrioritizedTask(const PrioritizedTask&) = default;

        bool operator<(const PrioritizedTask& other) const
        {
            return m_priority > other.m_priority;
        }
        Priority_t m_priority;
        std::shared_ptr<ITPTask> m_task;
        
    };

    WaitableQueue<PrioritizedTask, PriorityQueue<PrioritizedTask>> m_queue;
    size_t m_num_of_threads;

    std::unordered_map<std::thread::id, std::thread> m_threads;

    std::condition_variable m_pause_cv;
    std::mutex m_pause_mutex;
    std::counting_semaphore<>m_pause_sem;

    static thread_local bool m_is_running;

    void AddNewThreads(size_t num_of_threads);
    void DestroyThreads(size_t num_of_threads);

    void ThreadFunc() noexcept;
    void PauseFunc() noexcept;
    std::thread::id DestroyFunc() noexcept;

};

//FutureTask:
    template<typename RET_VAL>
    ThreadPool::FutureTask<RET_VAL>::FutureTask(std::function<RET_VAL()> func)
        : m_func(func), m_sem(0)
    {
    }

    template<typename RET_VAL>
    void ThreadPool::FutureTask<RET_VAL>::Run()
    {
        m_result = m_func();
        m_sem.release();
    }

    template<typename RET_VAL>
    RET_VAL ThreadPool::FutureTask<RET_VAL>::GetResult() const
    {
        m_sem.acquire();
        return (m_result);
    }
} // namespace ilrd


#endif // IRLD_RD168_169_THREAD_POOL_HPP
