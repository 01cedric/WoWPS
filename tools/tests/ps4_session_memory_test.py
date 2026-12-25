"""Run the PS4 heap extension and controller latch with simulated kernel mappings."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
src = r'''
#include "platform/ps4/heap_growth.hpp"
#include "platform/ps4/session_control.hpp"
#include <orbis/libkernel.h>
#include <atomic>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <sys/mman.h>
#include <thread>
#include <vector>
using namespace wowee::platform::ps4;
constexpr size_t MiB = 1024*1024;
static std::atomic<size_t> flexible{216*MiB}, physical{0}, releases{0};
static bool mapFailure=false, refuseDirect=false, refuseFlexible=false;
size_t sceKernelGetDirectMemorySize() { return size_t(4096)*MiB; }
int32_t sceKernelAvailableFlexibleMemorySize(size_t ptr) {
    *reinterpret_cast<size_t*>(ptr) = flexible.load();
    return 0;
}
int32_t sceKernelAllocateDirectMemory(off_t lo, off_t hi, size_t size, size_t align, int32_t kind, off_t* ptr) {
    assert(lo==0 && size_t(hi)==sceKernelGetDirectMemorySize());
    assert(kind==ORBIS_KERNEL_WB_ONION && align==16384 && size%align==0);
    if (refuseDirect) return -1;
    *ptr=physical.fetch_add(size);
    return 0;
}
int32_t sceKernelMapDirectMemory(void** p, size_t bytes, int32_t flags, int32_t mode, off_t offset,size_t align) {
    assert(flags==ORBIS_KERNEL_PROT_CPU_RW && mode==0 && bytes && !(offset%align));
    if (mapFailure) return -1;
    *p=reinterpret_cast<void*>(size_t(0x100000000ull)+offset);
    return 0;
}
int32_t sceKernelReleaseDirectMemory(off_t,size_t bytes) {physical-=bytes; ++releases;return 0;}
int32_t sceKernelMunmap(void*, size_t) {std::abort();}
extern "C" void* __mmap(void*,size_t n,int,int,int,off_t) {
    if(refuseFlexible || n>flexible.load()){errno=ENOMEM;return MAP_FAILED;}
    return reinterpret_cast<void*>(size_t(0x400000000ull)+flexible.fetch_sub(n)-n);
}
extern "C" void* __wrap___expand_heap(size_t*);
static void extend(size_t expected=2*MiB) {
    size_t size=256;
    errno=EAGAIN;
    assert(__wrap___expand_heap(&size) && size==expected && errno==EAGAIN);
}
int main() {
    SessionControl game;
    assert(!game.poll(true,true,true));
    assert(!game.poll(true,false,true));
    assert(game.poll(true,true,false) && game.action==SessionAction::Launcher);
    SessionControl title;
    assert(!title.pollTitle(true,false,true));
    assert(!title.pollTitle(true,true,false) && title.action==SessionAction::None);
    assert(!title.pollTitle(true,true,true));
    assert(!title.pollTitle(true,false,true));
    assert(title.pollTitle(true,true,true) && title.action==SessionAction::Launcher);
    SessionControl launcher;
    assert(!launcher.poll(true,true,true) && !launcher.poll(false,false,true));
    assert(!launcher.poll(true,true,true) && !launcher.poll(true,false,true));
    assert(launcher.poll(true,true,true) && launcher.action==SessionAction::Exit);
    assert(!launcher.poll(true,true,true));

    extend();
    assert(physical==0 && flexible==214*MiB);
    enableWorldArenas();
    for(int i=0;i<107;++i) extend();
    assert(flexible==214*MiB && directArenaBytes()==214*MiB && physical==214*MiB);
    assert(!directArenaFallbacks());
    mapFailure=true; extend(); mapFailure=false;
    assert(physical==214*MiB && releases==1 && flexible==212*MiB);
    refuseDirect=true; extend(); refuseDirect=false;
    assert(physical==214*MiB && flexible==210*MiB);
    std::vector<std::thread> threads;
    for(int i=0;i<4;++i)threads.emplace_back([]{for(int k=0;k<25;++k)extend();});
    for(auto& t:threads)t.join();
    assert(directArenaBytes()==384*MiB && physical==384*MiB && flexible==180*MiB);
    assert(directArenaFallbacks()==17);
    flexible=10*MiB;
    extend(16384);
    assert(flexible==10*MiB-16384);
    refuseFlexible=true;
    size_t n=400;
    assert(!__wrap___expand_heap(&n) && n==400 && errno==ENOMEM);
    n=std::numeric_limits<size_t>::max();
    assert(!__wrap___expand_heap(&n) && errno==ENOMEM);
    assert(!__wrap___expand_heap(nullptr) && errno==EINVAL);
    std::puts("PASS Options edges, 107 arena extensions, concurrent quota, rollback and low-memory fallback");
}
'''
with tempfile.TemporaryDirectory() as name:
    base = Path(name)
    (base/'orbis').mkdir()
    header = (root/'tools/tests/stubs/cpu_geometry/orbis/libkernel.h').read_text()
    (base/'orbis/libkernel.h').write_text(header+'\nint32_t sceKernelAvailableFlexibleMemorySize(size_t);\n')
    (base/'session.cpp').write_text(src)
    exe=base/'test'
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-pthread','-O2','-ffunction-sections',
                    '-fdata-sections','-Wl,--gc-sections','-I'+str(base),'-I'+str(root/'include'),
                    str(base/'session.cpp'),str(root/'src/platform/ps4/heap_ps4.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
