#include "AllocationCounter.h"

#include <cstdlib>
#include <new>

#if CHIMEDES_COUNT_ALLOCATIONS

namespace
{
    thread_local long counter = 0;
}

extern "C"
{
    void* __real_malloc (std::size_t);
    void* __real_calloc (std::size_t, std::size_t);
    void* __real_realloc (void*, std::size_t);
    void  __real_free (void*);

    void* __wrap_malloc (std::size_t size)                  { ++counter; return __real_malloc (size); }
    void* __wrap_calloc (std::size_t n, std::size_t size)   { ++counter; return __real_calloc (n, size); }
    void* __wrap_realloc (void* p, std::size_t size)        { ++counter; return __real_realloc (p, size); }
    void  __wrap_free (void* p)                             { if (p != nullptr) ++counter; __real_free (p); }
}

// new and delete live in the standard library, where the linker does not wrap malloc.
void* operator new (std::size_t size)
{
    if (auto* p = std::malloc (size > 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

void operator delete (void* p) noexcept                { std::free (p); }
void operator delete (void* p, std::size_t) noexcept   { std::free (p); }

bool allocations::available()             { return true; }
long allocations::changesInThisThread()   { return counter; }

#else

bool allocations::available()             { return false; }
long allocations::changesInThisThread()   { return 0; }

#endif
