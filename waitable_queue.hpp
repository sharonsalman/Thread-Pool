#ifndef IRLD_RD168_169_WAITABLE_QUEUE_HPP
#define IRLD_RD168_169_WAITABLE_QUEUE_HPP

#include <condition_variable>
#include <cstdio> // std
#include <mutex>
#include <queue> //queue
#include <stdexcept>


namespace ilrd
{
    
    /**
    * T Type of item to store.
    * Q Queue-like container with:
    *      void push(const T&);
    *      void pop();
    *      T& front();
    *      bool empty() const;
    */
    template <typename T,typename Q = std::queue<T>>
    class WaitableQueue
    {
        public:
        explicit WaitableQueue() = default;
        ~WaitableQueue() = default;
        WaitableQueue(const WaitableQueue& other) = delete;
        WaitableQueue& operator=(const WaitableQueue& other) = delete;
        
        // Push new item to the queue
        void Push(const T& item);
        // Pop an item for the queue, if empty wait item available
        void Pop(T& ret);
        // Pop an item but if only wait the timeout if the queue is empty
        void Pop(T& ret,size_t miliseconds_timeout);
        
        /* IsEmpty() is non-blocking and provides a momentary snapshot only.
        * Do not rely on it for synchronization logic. */
        bool IsEmpty() const;
        private:
        mutable std::timed_mutex m_mutex;
        std::condition_variable_any m_cond_var;
        Q m_queue;
    
};

template <typename T>
class PriorityQueue: private std::priority_queue<T>
{
    public:
    using std::priority_queue<T>::push;
    using std::priority_queue<T>::pop;
    using std::priority_queue<T>::empty;
    const T& front() const;
}; // class PriorityQueue

template<typename T>
const T& PriorityQueue<T>::front() const
{
    return (std::priority_queue<T>::top());
}

template<typename T , typename Q>
void WaitableQueue<T,Q>::Push(const T& item)
{
    std::unique_lock<std::timed_mutex> lock(m_mutex);
    m_queue.push(item);
    m_cond_var.notify_one();
}

template<typename T , typename Q>
void WaitableQueue<T,Q>::Pop(T& ret)
{
    std::unique_lock<std::timed_mutex> lock(m_mutex);
    m_cond_var.wait(lock, [this] {return !m_queue.empty();});
    ret = m_queue.front();
    m_queue.pop();
}

template<typename T, typename Q>
void WaitableQueue<T,Q>::Pop(T& ret, size_t miliseconds_timeout)
{
    std::unique_lock<std::timed_mutex> lock(m_mutex);
    
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(miliseconds_timeout);
    
    if(!m_cond_var.wait_until(lock, deadline, [this] {return !m_queue.empty();}))
    {
        throw std::runtime_error("Timeout reached");
    }
    
    ret = m_queue.front();
    m_queue.pop();
    
}
template<typename T, typename Q>
bool WaitableQueue<T,Q>::IsEmpty() const
{
    std::unique_lock<std::timed_mutex> lock(m_mutex);
    return(m_queue.empty());
}

} //ilrd
#endif // IRLD_RD168_169_WAITABLE_QUEUE_HPP