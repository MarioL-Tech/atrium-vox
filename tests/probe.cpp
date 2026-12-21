#include "../firmware/esp32c3/main/probe.hpp"
#include <cstdio>

int main() {
    static vox::Probe probe;
    if (!probe.run()) return 1;
    std::printf("PASS: synthetic probe (host only), bytes=%zu pixels=%08x\n",
                sizeof(probe),unsigned(probe.checksum));
}
