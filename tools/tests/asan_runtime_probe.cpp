// Deliberate invalid read: an instrumented toolchain must reject this probe.
#include <cstdlib>
#include <limits>
int main(int argc, char**) {
    if (argc > 1) {
        volatile int value = std::numeric_limits<int>::max();
        return value + 1; // Deliberate signed overflow: UBSan must reject it.
    }
    auto* data = static_cast<int*>(std::malloc(sizeof(int)));
    if (!data) return 2;
    *data = 17;
    std::free(data);
    return *static_cast<volatile int*>(data);
}
