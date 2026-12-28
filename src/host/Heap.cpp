// Counts what the game has allocated, for the test that nothing piles up from match to match.
// heapTrace() and heapReport() also tell from where: addr2line reads the addresses.
#include "host/Host.hpp"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <new>

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned short __stdcall RtlCaptureStackBackTrace(unsigned long, unsigned long, void**, unsigned long*);
extern "C" __declspec(dllimport) void* __stdcall GetModuleHandleA(const char*);
#endif

namespace host {
long long heapBytes, heapBlocks;

namespace {
struct alignas(16) Block { size_t size; void* from[7]; };
}
// Blocks since the last call that are still there, by who asked for them.
static bool tracing;
template <class T> struct Plain {                      // must not count itself
    using value_type = T;
    Plain() = default;
    template <class U> Plain(const Plain<U>&) {}
    T* allocate(size_t n) { return static_cast<T*>(malloc(n * sizeof(T))); }
    void deallocate(T* p, size_t) { free(p); }
    template <class U> bool operator==(const Plain<U>&) const { return true; }
};
using Live = std::map<Block*, long long, std::less<>, Plain<std::pair<Block* const, long long>>>;
static Live& live() { static Live& m = *new (malloc(sizeof(Live))) Live; return m; }   // never ends: objects are freed after main()
static long long serial;
void heapTrace() { tracing = true; live().clear(); }
void heapReport(const char* file) {
    FILE* f = fopen(file, "w");
#ifdef _WIN32
    char* const base = static_cast<char*>(GetModuleHandleA(nullptr));
#else
    char* const base = nullptr;
#endif
    for (const auto& [b, n] : live()) {
        fprintf(f, "%lld %zu", n, b->size);
        for (void* p : b->from) fprintf(f, " %llx", static_cast<char*>(p) - base + 0x140000000ll);
        fprintf(f, "\n");
    }
    fclose(f);
}
}

#ifdef COUNT_HEAP
void* operator new(size_t n) {
    using namespace host;
    auto* b = static_cast<Block*>(calloc(1, sizeof(Block) + n));   // zero, as on the DS
    if (!b) abort();
    b->size = n;
    heapBytes += n; ++heapBlocks;
    if (tracing) {
#ifdef _WIN32
        RtlCaptureStackBackTrace(1, 7, b->from, nullptr);
#endif
        live()[b] = ++serial;
    }
    return b + 1;
}
void operator delete(void* p) noexcept {
    using namespace host;
    if (!p) return;
    auto* b = static_cast<Block*>(p) - 1;
    heapBytes -= b->size; --heapBlocks;
    if (tracing) live().erase(b);
    free(b);
}
void* operator new[](size_t n) { return operator new(n); }
void operator delete[](void* p) noexcept { operator delete(p); }
void operator delete(void* p, size_t) noexcept { operator delete(p); }
void operator delete[](void* p, size_t) noexcept { operator delete(p); }
#endif
