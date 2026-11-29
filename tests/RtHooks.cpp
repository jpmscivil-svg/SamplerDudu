// Allocation and lock detection for audio-thread sections (T-RT-1). Disabled under sanitizers, which own these symbols.
#include "sd/RtCheck.h"
#include <cstdlib>
#include <new>

#if defined (__SANITIZE_ADDRESS__) || defined (__SANITIZE_THREAD__)
 #define SD_NO_RT_HOOKS 1
#elif defined (__has_feature)
 #if __has_feature (address_sanitizer) || __has_feature (thread_sanitizer)
  #define SD_NO_RT_HOOKS 1
 #endif
#endif

#ifndef SD_NO_RT_HOOKS
static void* sdAlloc (std::size_t n)
{
    if (sd::rt::depth > 0) sd::rt::allocations.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (n ? n : 1)) return p;
    throw std::bad_alloc();
}
static void sdFree (void* p) noexcept
{
    if (p != nullptr && sd::rt::depth > 0) sd::rt::frees.fetch_add (1, std::memory_order_relaxed);
    std::free (p);
}
void* operator new (std::size_t n) { return sdAlloc (n); }
void* operator new[] (std::size_t n) { return sdAlloc (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { try { return sdAlloc (n); } catch (...) { return nullptr; } }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { try { return sdAlloc (n); } catch (...) { return nullptr; } }
void operator delete (void* p) noexcept { sdFree (p); }
void operator delete[] (void* p) noexcept { sdFree (p); }
void operator delete (void* p, std::size_t) noexcept { sdFree (p); }
void operator delete[] (void* p, std::size_t) noexcept { sdFree (p); }

 #if defined (__linux__)
  #include <dlfcn.h>
  #include <pthread.h>
using LockFn = int (*) (pthread_mutex_t*);
static LockFn realLock = nullptr;
__attribute__ ((constructor)) static void sdResolveLock() { realLock = (LockFn) dlsym (RTLD_NEXT, "pthread_mutex_lock"); }
extern "C" int pthread_mutex_lock (pthread_mutex_t* m)
{
    if (sd::rt::depth > 0) sd::rt::locks.fetch_add (1, std::memory_order_relaxed);
    if (realLock == nullptr) sdResolveLock();
    return realLock (m);
}
 #endif
namespace sd::rt { bool hooksActive() { return true; } }
#else
namespace sd::rt { bool hooksActive() { return false; } }
#endif
