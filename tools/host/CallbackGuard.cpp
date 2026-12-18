#include "CallbackGuard.h"
#include <cstdio>
#include <cstdlib>
#include <mutex>
#ifdef __APPLE__
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#include <mach/mach_time.h>
#endif
namespace cumulus {
CallbackGuard*& CallbackGuard::current() noexcept {
    static thread_local CallbackGuard* active=nullptr;
    return active;
}
#if defined(__APPLE__) && !defined(CUMULUS_SANITIZED)
// Only the diagnostic host links this library. dyld redirects imports from
// other images (including a dynamically loaded effect) into these wrappers.
#define WATCH(fn,kind,ret,args,call) \
static ret observe_##fn args { CallbackGuard::record(Trap::kind); return fn call; } \
__attribute__((used,section("__DATA,__interpose"))) static const struct { \
    decltype(&observe_##fn) replacement; decltype(&fn) original; \
} pair_##fn = {observe_##fn,fn};
WATCH(malloc, Allocate,void*,(size_t n),(n))
WATCH(calloc, Allocate,void*,(size_t n,size_t s),(n,s))
WATCH(realloc, Allocate,void*,(void* p,size_t n),(p,n))
WATCH(free, Free,void,(void* p),(p))
WATCH(pthread_mutex_lock, Lock,int,(pthread_mutex_t* p),(p))
WATCH(pthread_cond_wait, Wait,int,(pthread_cond_t* c,pthread_mutex_t* p),(c,p))
WATCH(usleep, Wait,int,(useconds_t n),(n))
WATCH(fopen, File,FILE*,(const char* p,const char* m),(p,m))
WATCH(read, File,ssize_t,(int f,void* p,size_t n),(f,p,n))
WATCH(write, File,ssize_t,(int f,const void* p,size_t n),(f,p,n))
WATCH(socket, Network,int,(int d,int t,int p),(d,t,p))
WATCH(send, Network,ssize_t,(int f,const void* p,size_t n,int flags),(f,p,n,flags))
WATCH(recv, Network,ssize_t,(int f,void* p,size_t n,int flags),(f,p,n,flags))
WATCH(fputs, Log,int,(const char* s,FILE* f),(s,f))
WATCH(pthread_once, LazyInit,int,(pthread_once_t* p,void(*init)()),(p,init))
#endif
}
