// 4.1504 package 1: the per-frame CPU-side cost counters behind the performance HUD's
// "Commands" lines and the [WORLD_PERF] log fields.
// Build: g++ -std=c++20 -pthread -Iinclude -Ips4/third_party/ps4_vulkan/include \
//        tools/tests/render_frame_counters_test.cpp -o /tmp/t && /tmp/t
#include "rendering/render_frame_counters.hpp"

#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

using namespace wowee::rendering;

int main() {
    auto& sink = RenderFrameCounterSink::instance();
    sink.resetForTest();

    // One frame recorded by five workers at once, as the parallel secondaries do.
    std::vector<std::thread> workers;
    for (int w = 0; w < 5; ++w) {
        workers.emplace_back([&sink] {
            for (int i = 0; i < 1000; ++i) {
                sink.pipelineBind();
                sink.descriptorBind();
                sink.draw(2);
            }
            sink.indirectDraw();
            sink.dispatch();
        });
    }
    for (auto& t : workers) t.join();
    sink.uploadBatch(4096);
    sink.uploadBatch(1024);
    sink.endFrame();

    const RenderFrameCounters& c = sink.lastFrame();
    assert(c.draws == 5000 && c.instances == 10000 && c.pipelineBinds == 5000 && c.descriptorBinds == 5000);
    assert(c.indirectDraws == 5 && c.dispatches == 5);
    assert(c.uploadBatches == 2 && c.uploadBytes == 5120);
    assert(c.frames == 1);

    // The next frame starts from zero; the closed frame stays readable until the next close.
    sink.draw(1);
    assert(sink.lastFrame().draws == 5000);
    sink.endFrame();
    assert(sink.lastFrame().draws == 1 && sink.lastFrame().pipelineBinds == 0 && sink.lastFrame().frames == 2);
    sink.endFrame();
    assert(sink.lastFrame().draws == 0 && sink.lastFrame().frames == 3);

    std::puts("PASS: per-frame render counters - concurrent recording, frame close and reset");
    return 0;
}
