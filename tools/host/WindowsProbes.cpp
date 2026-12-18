// MSVC x64 diagnostics only. Resolve calls at link time inside our own test
// targets. The guard DLL forwards them to the normal runtime. No process-wide
// configuration or changes to the release module.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include "CallbackGuard.h"
using namespace cumulus;
#ifdef CUMULUS_PROBE_PROVIDER
#define PROBE(fn,kind,result,args,call) \
extern "C" __declspec(dllexport) result checked_##fn args { \
    CallbackGuard::record(Trap::kind); return fn call; }
#else
#define PROBE(fn,kind,result,args,call) \
extern "C" result checked_##fn args; \
extern "C" { auto __imp_##fn = &checked_##fn; }
#endif

PROBE(malloc,Allocate,void*,(size_t n),(n))
PROBE(calloc,Allocate,void*,(size_t n,size_t s),(n,s))
PROBE(realloc,Allocate,void*,(void* p,size_t n),(p,n))
PROBE(free,Free,void,(void* p),(p))
PROBE(HeapAlloc,Allocate,LPVOID,(HANDLE h,DWORD f,SIZE_T size),(h,f,size))
PROBE(HeapFree,Free,BOOL,(HANDLE h,DWORD f,LPVOID p),(h,f,p))
PROBE(EnterCriticalSection,Lock,void,(LPCRITICAL_SECTION lock),(lock))
PROBE(AcquireSRWLockExclusive,Lock,void,(PSRWLOCK lock),(lock))
PROBE(AcquireSRWLockShared,Lock,void,(PSRWLOCK lock),(lock))
PROBE(WaitForSingleObject,Wait,DWORD,(HANDLE h,DWORD t),(h,t))
PROBE(Sleep,Wait,void,(DWORD t),(t))
PROBE(fopen,File,FILE*,(const char* path,const char* mode),(path,mode))
PROBE(ReadFile,File,BOOL,(HANDLE h,void* p,DWORD n,DWORD* m,OVERLAPPED* o),(h,p,n,m,o))
PROBE(WriteFile,File,BOOL,(HANDLE h,const void* p,DWORD n,DWORD* m,OVERLAPPED* o),(h,p,n,m,o))
PROBE(socket,Network,SOCKET,(int a,int t,int p),(a,t,p))
PROBE(send,Network,BOOL,(SOCKET s,const char* p,int n,int f),(s,p,n,f))
PROBE(recv,Network,BOOL,(SOCKET s,char* p,int n,int f),(s,p,n,f))
PROBE(fputs,Log,int,(const char* text,FILE* stream),(text,stream))
PROBE(OutputDebugStringA,Log,void,(const char* text),(text))
PROBE(OutputDebugStringW,Log,void,(const wchar_t* text),(text))
PROBE(InitOnceExecuteOnce,LazyInit,BOOL,(PINIT_ONCE state,PINIT_ONCE_FN fn,PVOID p,PVOID* c),(state,fn,p,c))
