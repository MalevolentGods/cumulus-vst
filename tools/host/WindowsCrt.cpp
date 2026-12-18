// Some statically linked C++ runtime objects call the two CRT entry points
// directly. Resolve those alongside the diagnostic target's imported calls.
extern "C" void* checked_malloc(size_t);
extern "C" void checked_free(void*);
extern "C" void* malloc(size_t bytes) {return checked_malloc(bytes);}
extern "C" void free(void* ptr) {checked_free(ptr);}
