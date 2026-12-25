// B32: bounded flexible-memory arena growth for the supplied OpenOrbis libc.
// The native allocator owns block headers, free lists, coalescing and locks.
// Only its __expand_heap kernel-mapping backend is replaced. In particular,
// mapped large allocations and B31's bounded realloc shrink remain unchanged.
#include "platform/ps4/heap_growth.hpp"
#include <orbis/libkernel.h>
#include "platform/ps4/session_control.hpp"
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <limits>
#include <sys/mman.h>
#include <sys/types.h>

extern "C" void* __mmap(void*, std::size_t, int, int, int, off_t);
namespace {
static_assert(std::atomic<std::size_t>::is_always_lock_free);
std::atomic<std::size_t> mappedBytes{0}, extensions{0}, largestMapping{0}, mappingFailures{0};
// Only the native libc arena backend uses these mappings. Unlike large
// individual mmap allocations, arenas live until process replacement. Never
// unmap them while musl can still have bin links or live blocks inside them.
constexpr size_t MiB = 1024 * 1024;
std::atomic<size_t> arenaLimit{0}, directBytes{0}, fallbackCount{0};
void* directArena(size_t bytes) noexcept {
    constexpr auto page = wowee::platform::ps4::kHeapPageBytes;
    const size_t limit = arenaLimit.load(std::memory_order_acquire);
    if (!bytes || bytes > limit) return nullptr;
    auto used = directBytes.load(std::memory_order_relaxed);
    do {
        if (used > limit - bytes) return nullptr;
    } while (!directBytes.compare_exchange_weak(used, used + bytes, std::memory_order_relaxed));
    // This runs under malloc's expansion lock. No logging, containers or
    // other allocating services are safe in this path.
    off_t offset = 0;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), bytes, page,
                                      ORBIS_KERNEL_WB_ONION, &offset) >= 0) {
        void* ptr = nullptr;
        if (sceKernelMapDirectMemory(&ptr, bytes, ORBIS_KERNEL_PROT_CPU_RW, 0, offset, page) >= 0)
            return ptr;
        if (sceKernelReleaseDirectMemory(offset, bytes) < 0) return nullptr;
    }
    directBytes.fetch_sub(bytes, std::memory_order_relaxed);
    return nullptr;
}
void recordMapping(std::size_t bytes) noexcept {
    mappedBytes.fetch_add(bytes, std::memory_order_relaxed);
    extensions.fetch_add(1, std::memory_order_relaxed);
    auto largest = largestMapping.load(std::memory_order_relaxed);
    while (largest < bytes && !largestMapping.compare_exchange_weak(
        largest, bytes, std::memory_order_relaxed)) {}
}
}
namespace wowee::platform::ps4 {
void enableWorldArenas() noexcept {
    // Leave direct memory for graphics, spell arrays and geometry. Use at
    // most one tenth of the process pool and commit only on actual demand.
    const auto tenth = (sceKernelGetDirectMemorySize() / 10) & ~(kHeapGrowthReserveBytes - 1);
    arenaLimit.store(tenth < 384 * MiB ? tenth : 384 * MiB, std::memory_order_release);
}
std::size_t directArenaBytes() noexcept { return directBytes.load(std::memory_order_relaxed); }
std::size_t directArenaFallbacks() noexcept { return fallbackCount.load(std::memory_order_relaxed); }
HeapGrowthStats heapGrowthStats() noexcept {
    return {mappedBytes.load(std::memory_order_relaxed),
            extensions.load(std::memory_order_relaxed),
            largestMapping.load(std::memory_order_relaxed),
            mappingFailures.load(std::memory_order_relaxed)};
}
}

extern "C" void* __wrap___expand_heap(std::size_t* requested) {
    using namespace wowee::platform::ps4;
    if (!requested) { errno = EINVAL; return nullptr; }
    // Match musl's signed-pointer-size bound before rounding to a PS4 page.
    constexpr auto limit = static_cast<std::size_t>(
        std::numeric_limits<std::ptrdiff_t>::max()) - kHeapPageBytes;
    if (*requested > limit) { errno = ENOMEM; return nullptr; }
    const std::size_t needed = (*requested + kHeapPageBytes - 1) & ~(kHeapPageBytes - 1);
    const std::size_t preferred = needed > kHeapGrowthReserveBytes
        ? needed : kHeapGrowthReserveBytes;
    const int savedErrno = errno;
    // Preserve flexible pages for large transient allocations, decompression,
    // thread stacks and system services. Never inflate the free-page reading.
    size_t reserve = preferred;
    if (arenaLimit.load(std::memory_order_relaxed)) {
        if (void* arena = directArena(preferred)) {
            *requested = preferred;
            recordMapping(preferred);
            errno = savedErrno;
            return arena;
        }
        fallbackCount.fetch_add(1, std::memory_order_relaxed);
        size_t freeBytes = 0;
        if (needed && sceKernelAvailableFlexibleMemorySize(reinterpret_cast<size_t>(&freeBytes)) == 0 &&
            freeBytes < 64 * MiB) reserve = needed;
    }
    void* block = __mmap(nullptr, reserve, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    std::size_t mapped = reserve;
    if (block == MAP_FAILED) {
        mappingFailures.fetch_add(1, std::memory_order_relaxed);
        // A failure to reserve slack does not mean the actual request cannot
        // fit. Try exactly the rounded request, but never retry size zero.
        if (!needed || needed == reserve) return nullptr;
        block = __mmap(nullptr, needed, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (block == MAP_FAILED) {
            mappingFailures.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        mapped = needed;
    }
    *requested = mapped; // Native malloc must know the entire mapping size.
    recordMapping(mapped);
    errno = savedErrno;
    return block;
}

// Preserve the standard vector ABI used by the realm and its readers. Only
// whole spell arrays built on the entry thread use write-back direct pages.
// A catalog can outlive the import scope and be released by another thread.
#include <new>
#include <mutex>
namespace {
constexpr size_t spellLimit=448u*1024u*1024u;
constexpr size_t minimumSpellBlock=1024u*1024u;
constexpr size_t page=wowee::platform::ps4::kHeapPageBytes;
struct SpellBlock { void* base=nullptr; off_t physical=0; size_t size=0; };
SpellBlock spellBlocks[32];
std::mutex spellLock;
size_t spellMapped=0;
thread_local size_t spellStride=0;

void* mapSpells(size_t bytes) {
    if(bytes>spellLimit) throw std::bad_alloc();
    const size_t size=(bytes+page-1)&~(page-1);
    std::lock_guard<std::mutex> lock(spellLock);
    if(spellMapped>spellLimit-size) throw std::bad_alloc();
    for(auto& slot:spellBlocks) {
        if(slot.size)continue;
        off_t offset=0;
        if(sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),size,page,
                ORBIS_KERNEL_WB_ONION,&offset)<0)break;
        void* ptr=nullptr;
        if(sceKernelMapDirectMemory(&ptr,size,ORBIS_KERNEL_PROT_CPU_RW,0,offset,page)<0) {
            if(sceKernelReleaseDirectMemory(offset,size)<0)spellMapped+=size;
            break;
        }
        slot={ptr,offset,size};
        spellMapped+=size;
        return ptr;
    }
    throw std::bad_alloc();
}
bool freeSpells(void* ptr) noexcept {
    if(!ptr || (reinterpret_cast<uintptr_t>(ptr)&(page-1)))return false;
    std::lock_guard<std::mutex> lock(spellLock);
    for(auto& slot:spellBlocks) {
        if(slot.base!=ptr)continue;
        if(sceKernelMunmap(ptr,slot.size)<0)return true;
        if(sceKernelReleaseDirectMemory(slot.physical,slot.size)>=0)spellMapped-=slot.size;
        slot={};
        return true;
    }
    return false;
}
}
namespace wowee::platform::ps4 {
SpellStorageScope::SpellStorageScope(size_t stride) noexcept : previous_(spellStride) {spellStride=stride;}
SpellStorageScope::~SpellStorageScope() {spellStride=previous_;}
size_t spellStorageBytes() noexcept {
    std::lock_guard<std::mutex> lock(spellLock);
    return spellMapped;
}
}
extern "C" void* __real__Znwm(size_t);
extern "C" void __real__ZdlPv(void*) noexcept;
extern "C" void __real__ZdlPvm(void*,size_t) noexcept;
extern "C" void* __wrap__Znwm(size_t bytes) {
    if(bytes>=minimumSpellBlock && spellStride && bytes%spellStride==0)return mapSpells(bytes);
    return __real__Znwm(bytes);
}
extern "C" void __wrap__ZdlPv(void* ptr) noexcept {
    if(!freeSpells(ptr))__real__ZdlPv(ptr);
}
extern "C" void __wrap__ZdlPvm(void* ptr,size_t size) noexcept {
    if(!freeSpells(ptr))__real__ZdlPvm(ptr,size);
}
