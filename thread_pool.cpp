#include "thread_pool.hpp"
#include <iostream>

namespace ilrd
{
    thread_local bool ThreadPool::m_is_running = true;

    ThreadPool::ThreadPool(size_t numThreads) :m_num_of_threads(0) , m_pause_sem(0)
    {
        AddNewThreads(numThreads);
    }

    ThreadPool::~ThreadPool() noexcept
    {
        try
        {
            DestroyThreads(m_num_of_threads);
        }
        catch (const std::exception& e)
        {
            std::cerr << "~ThreadPool failed" << e.what() << std::endl;
        }
    }

    void ThreadPool::AddNewThreads(size_t num_of_threads)
    {
        for(size_t i = 0; i < num_of_threads; ++i)
        {
            std::thread t ([this]() {this->ThreadFunc(); });
            m_threads.emplace(t.get_id(), std::move(t));

            ++m_num_of_threads;
        }
    }

    void ThreadPool::ThreadFunc() noexcept
    {
        try
        {
            m_is_running = true;
            while(m_is_running)
            {
                PrioritizedTask task;
                m_queue.Pop(task);

                task.m_task->Run();
            }
        }
        catch (const std::exception& e)
        {
            std::cerr << "ThreadFunc failed" << e.what() << std::endl;
        }
    }

    void ThreadPool::DestroyThreads(size_t num_of_threads)
    {
       std::vector<std::shared_ptr<FutureTask<std::thread::id>>> destroy_tasks;

        for(size_t i = 0; i < num_of_threads; ++i)
        {
            auto task_ptr = std::make_shared<FutureTask<std::thread::id>>(
                [this]() { return DestroyFunc();});

            destroy_tasks.push_back(task_ptr);
            AddTask(task_ptr, ThreadPool::Priority_t::PRIVATE);
        }

        for(auto& task : destroy_tasks)
        {
            std::thread::id thread_id = task->GetResult();
            m_threads[thread_id].join();
            m_threads.erase(thread_id);
            --m_num_of_threads;
        }
    }

    std::thread::id ThreadPool::DestroyFunc() noexcept
    {
        m_is_running = false;
        return (std::this_thread::get_id());
    }

    void ThreadPool::Pause()
    {
        for(size_t i = 0; i < m_num_of_threads; ++i)
        {
            auto task_ptr = std::make_shared<FunctionTask>(FunctionTask([this]() {PauseFunc();}));
            AddTask(task_ptr, ilrd::ThreadPool::Priority_t::PRIVATE);
        }

        for(size_t i = 0; i < m_num_of_threads; ++i)
        {
            m_pause_sem.acquire();
        }
    }

    void ThreadPool::PauseFunc() noexcept
    {
        try
        {
            m_pause_sem.release();
            std::unique_lock<std::mutex>lock(m_pause_mutex);
            m_pause_cv.wait(lock);

        } catch (const std::exception& e)
        {
            std::cerr << "PauseFunc failed" << e.what() << std::endl;
        }
    }

     void ThreadPool::Resume() noexcept
    {
       m_pause_cv.notify_all();
    }

    void ThreadPool::SetNumberOfThreads(size_t new_thread_num)
    {
        if(new_thread_num > m_num_of_threads)
        {
            AddNewThreads((new_thread_num - m_num_of_threads));
        }

        if (new_thread_num < m_num_of_threads)
        {
            DestroyThreads((m_num_of_threads- new_thread_num));
        }
    }

    void ThreadPool::AddTask(std::shared_ptr<ThreadPool::ITPTask> sharedp, Priority_t priority)
    {
        m_queue.Push(PrioritizedTask(sharedp, priority));
    }

    //ITPTask:
    ThreadPool::ITPTask::~ITPTask()
    {
    }

    // FunctionTask:
    ThreadPool::FunctionTask::FunctionTask(std::function<void()> task) : m_task(task)
    {
    }

    ThreadPool::PrioritizedTask::PrioritizedTask(std::shared_ptr<ThreadPool::ITPTask>task, Priority_t priority) :
    m_priority(priority), m_task(task)
    {

    }
    void ThreadPool::FunctionTask::Run()
    {
        m_task();
    }

    ThreadPool::PrioritizedTask::PrioritizedTask()
    : m_priority(LOW), m_task(nullptr)
    {
    }

}