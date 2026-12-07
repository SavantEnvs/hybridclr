// Stand-in for Unity baselib's ReentrantLock (baselib is not public): a std::recursive_mutex.
#pragma once
#include <mutex>
#include <stdint.h>
namespace baselib
{
namespace il2cpp_baselib
{
    typedef uint32_t timeout_ms;
    class ReentrantLock
    {
    public:
        void Acquire() { m_.lock(); }
        bool TryAcquire() { return m_.try_lock(); }
        bool TryTimedAcquire(timeout_ms) { return m_.try_lock(); }
        void Release() { m_.unlock(); }
        template<typename F> void AcquireScoped(const F& f) { std::lock_guard<std::recursive_mutex> g(m_); f(); }
    private:
        std::recursive_mutex m_;
    };
}
using namespace il2cpp_baselib;
}
