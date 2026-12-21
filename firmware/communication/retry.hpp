#pragma once
#include <algorithm>
#include <cstdint>

namespace vox {
// Only schedule attempts. No credentials, ability to reauthorize a session,
// or storage for old requests. Use elapsed time even across clock wrap.
class Retry {
    uint32_t started = 0;
    uint32_t delay = 0;
public:
    bool waiting() const { return delay!=0; }
    void cancel() { delay=0; }
    void lost(uint32_t now) { started=now; delay=1000; }
    bool due(uint32_t now) {
        if (!delay || now-started<delay) return false;
        started=now;
        delay=std::min<uint32_t>(delay*2,30000);
        return true;
    }
};
}
