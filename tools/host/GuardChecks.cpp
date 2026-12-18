#include "CallbackGuard.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#elif defined(__APPLE__)
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#endif
namespace cumulus {
bool CallbackGuard::detects(Trap op) {
#ifdef __APPLE__
    void* data = malloc(11);
    pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    pthread_once_t once=PTHREAD_ONCE_INIT;
    unsigned observed;
    {
        CallbackGuard guard;
        switch(op) {
        case Trap::Allocate: free(data); data=malloc(12); break;
        case Trap::Free: free(data); data=nullptr; break;
        case Trap::Lock: pthread_mutex_lock(&lock); pthread_mutex_unlock(&lock); break;
        case Trap::Wait: usleep(1); break;
        case Trap::File: if(auto f=fopen("/dev/null","r")) fclose(f); break;
        case Trap::Network: socket(-1,0,0); break;
        case Trap::Log: fputs("",stderr); break;
        case Trap::LazyInit: pthread_once(&once,[]{}); break;
        }
        observed=guard.violations();
    }
    free(data);
    return observed & (1u<<unsigned(op));
#elif defined(_WIN32)
    SRWLOCK lock=SRWLOCK_INIT;
    INIT_ONCE once=INIT_ONCE_STATIC_INIT;
    void* allocation=std::malloc(7);
    unsigned observed;
    {
        CallbackGuard guard;
        switch(op) {
        case Trap::Allocate: std::free(allocation); allocation=std::malloc(12); break;
        case Trap::Free: std::free(allocation); allocation=nullptr; break;
        case Trap::Lock: AcquireSRWLockExclusive(&lock); ReleaseSRWLockExclusive(&lock); break;
        case Trap::Wait: Sleep(0); break;
        case Trap::File: if(auto f=fopen("NUL","r")) fclose(f); break;
        case Trap::Network: socket(-1,0,0); break;
        case Trap::Log: OutputDebugStringA("Cumulus probe"); break;
        case Trap::LazyInit: InitOnceExecuteOnce(&once,[](PINIT_ONCE,PVOID,PVOID*) -> BOOL {
            return TRUE;
        },nullptr,nullptr); break;
        }
        observed=guard.violations();
    }
    std::free(allocation);
    return observed & (1u<<unsigned(op));
#else
    return false;
#endif
}
}
