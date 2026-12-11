#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace jam {
// Single waiter. Signals may coalesce: the worker drains the queue before
// sleeping. The audio callback never waits or takes the worker's mutex.
class WorkerSignal {
#ifdef _WIN32
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
public:
    WorkerSignal(){if(!event)throw std::runtime_error("Cannot create inference event");}
    ~WorkerSignal(){CloseHandle(event);}
    void signal() noexcept {SetEvent(event);}
    template<class Ready> void wait(Ready ready){
        if(!ready())WaitForSingleObject(event,INFINITE);
    }
#else
    // Portable core tests. Bound the lost-notification window when the
    // producer signals between the predicate check and entering the wait.
    std::condition_variable wake;
    std::mutex mutex;
public:
    WorkerSignal()=default;
    void signal() noexcept {wake.notify_one();}
    template<class Ready> void wait(Ready ready){
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock,std::chrono::milliseconds(20),ready);
    }
#endif
    WorkerSignal(const WorkerSignal&)=delete;
    WorkerSignal& operator=(const WorkerSignal&)=delete;
};
}
