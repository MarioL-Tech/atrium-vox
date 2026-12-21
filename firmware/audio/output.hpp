#pragma once
#include <array>
#include <cstdint>

namespace vox {
// Fixture only: mono 20 ms blocks at 24 kHz. No negotiated audio format.
using Block = std::array<int16_t, 480>;
using Ticket = uint64_t;

struct Sink {
    virtual void play(const Block&) = 0;
    // Must silence the local driver and flush hardware buffers synchronously.
    virtual void silence() = 0;
};

class Output {
    struct Entry { Block samples; uint32_t arrived; };
    std::array<Entry, 3> queue{};
    unsigned head = 0, count = 0;
    uint32_t next = 0;
    Sink& sink;
public:
    explicit Output(Sink& s) : sink(s) {}
    unsigned pending() const { return count; }
    void stop() {
        sink.silence();
        for (auto& entry : queue) entry.samples.fill(0);
        head = count = next = 0;
    }
    bool push(uint32_t seq, const Block& samples, uint32_t now) {
        if (seq != next || count == queue.size()) return false;
        queue[(head + count) % queue.size()] = {samples, now};
        ++count;
        ++next;
        return true;
    }
    bool play(uint32_t now, bool quiet, unsigned volume) {
        if (!count) return false;
        auto& entry = queue[head];
        if (now - entry.arrived >= 60) return false;
        if (quiet || volume!=100) for (auto& sample : entry.samples)
            sample = int(sample)*int(volume)/(quiet ? 400 : 100);
        sink.play(entry.samples);
        entry.samples.fill(0);
        head = (head + 1) % queue.size();
        --count;
        return true;
    }
};
}
