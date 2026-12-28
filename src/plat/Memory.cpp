// New memory starts as zeros. Some of the original's objects read variables that were
// never set; linked consoles must at least read the same. (For local variables the
// makefiles use -ftrivial-auto-var-init=zero.)
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define CHECKED_BUILD                                  // brings its own
#endif
#endif
#if !defined(CHECKED_BUILD) && !defined(COUNT_HEAP)            // or src/host/Heap.cpp
#include "plat/Files.hpp"
#include <cstdlib>
#include <cstring>
#include <new>

void* operator new(std::size_t size) {
    void* p = std::calloc(1, size ? size : 1);
    if (!p) plat::fatal("Out of memory.");
    return p;
}
void* operator new[](std::size_t size) { return operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
#endif
