#pragma once
#include "idle_painter.hpp"
#include <atomic>
#include <optional>

namespace vox {
// Offline only. One shared object per synthetic boot, off the task stack.
// The fake owner supplies a unique nonzero epoch and signed monotonic us.
// Both observations must be passive (no callbacks). Serialize epoch changes
// through check and issue; withdraw before other use or uncertain mapping.
// No real owner, activation mechanism or physical cutoff is provided.
template<class Bus,class Clock>
class DisplayWindow {
    enum class State : unsigned { Fresh, Display, UpdateOnly, Sealed };
    std::atomic<State> state{State::Fresh};
    static constexpr int64_t period=50000, motion=1800000, limit=2000000;
    // 4 MHz wire floors, not execution-time estimates.
    static constexpr int64_t seed=115530*2, patch=14244*2;
    Bus& bus;
    Clock& clock;
    int64_t origin=0,last=0,budget=motion;
    uint32_t epoch=0;
    bool selected=false,painterActive=false;
    std::optional<IdlePainter<DisplayWindow>> painter;

    bool current(int64_t cost=0) {
        if (!epoch || bus.exclusiveEpoch()!=epoch) return false;
        const int64_t now=clock.nowUs();
        if (now<last || now-origin>=budget-cost) return false;
        last=now;
        return true;
    }

    friend class IdlePainter<DisplayWindow>;
    friend class GC9A01<DisplayWindow>;
    uint32_t idleEpoch() { return painterActive && current() ? epoch : 0; }
    bool select(bool active) {
        if (active && !current()) return false;
        // A veto before assertion needs no release. After an attempted
        // assertion always release, even on a fault or expired clock.
        if (!active && !selected) return true;
        selected=active;
        return bus.select(active);
    }
    bool data(bool active) { return current() && bus.data(active); }
    bool write(const uint8_t* bytes,size_t size) {
        return size<=64 && current(2*int64_t(size)) && bus.write(bytes,size);
    }
    bool command(uint8_t cmd,const void* bytes=nullptr,size_t size=0) {
        return GC9A01<DisplayWindow>::transmit(*this,cmd,bytes,size) && current();
    }
    bool waitMs(unsigned ms) {
        const int64_t duration=int64_t(ms)*1000;
        if (!current(duration)) return false;
        const auto before=last;
        bus.delayMs(ms);
        return current() && last-before>=duration;
    }
    bool initialize() {
        if (!waitMs(20) || !bus.reset(true) || !waitMs(20) ||
            !bus.reset(false) || !waitMs(150)) return false;
        for (const auto& entry:gc9a01::reference) {
            if (entry.count>sizeof entry.parameters ||
                !command(entry.command,entry.parameters,entry.count)) return false;
            if (entry.delayMs && !waitMs(entry.delayMs)) return false;
        }
        return true;
    }

    bool animate(int64_t tick) {
        if (!current(seed)) return false;
        painterActive=true;
        painter.emplace(*this);
        if (!painter->draw(uint32_t(last/1000))) return false;
        // Always skip the slots crossed during a slow transfer. Sample the
        // actual time after waking, never enqueue missed poses.
        for (;;) {
            if (!current()) return false;
            const auto elapsed=last-origin;
            const auto next=(elapsed/period+1)*period;
            if (next>=motion-patch) return true;
            // The sink floors milliseconds to ticks before adding one
            // phase tick. Round the request, not the absolute slot.
            const auto delay=((next-elapsed+tick-1)/tick)*tick;
            if (!current(delay)) return false;
            bus.delayMs(unsigned(delay/1000));
            if (!current() || last-origin<next) return false;
            if (last-origin>=motion-patch) return true;
            if (!painter->draw(uint32_t(last/1000))) return false;
        }
    }

    bool sequence(int64_t tick) {
        if (!initialize()) return false;
        const bool ok=animate(tick);
        painterActive=false;
        painter.reset();
        if (!ok) return false;
        // Keep the remaining tail reserved even through D/C changes and
        // the final write checks. At 4 MHz each opcode costs at least 2 us.
        budget=limit-150000-2;
        if (!current(2) || !command(0x28)) return false;
        budget=limit-150000;
        if (!current(2) || !command(0x10)) return false;
        budget=limit;
        return waitMs(150);
    }
public:
    DisplayWindow(Bus& sink,Clock& timer):bus(sink),clock(timer) {}

    bool display(uint32_t suppliedEpoch,int64_t issuedUs) {
        State expected=State::Fresh;
        if (!state.compare_exchange_strong(expected,State::Display)) return false;
        epoch=suppliedEpoch;
        origin=last=issuedUs;
        // Consume even a refused handoff. Require the original first slot
        // before any bus access; setup counts against the same budget.
        // Passive, fixed scheduler quantum in us. Only whole ms that
        // divide both the original 20 ms and 150 ms minimums are supported.
        const int64_t tick=clock.tickUs();
        if (tick<=0 || tick%1000 || 10000%tick ||
            origin<0 || !current() || last-origin>=period || !bus.open()) {
            state.store(State::Sealed);
            return false;
        }
        const bool ok=sequence(tick);
        epoch=0;
        const bool clean=bus.close();
        state.store(ok && clean ? State::UpdateOnly : State::Sealed);
        return ok && clean;
    }

    // Claim BEFORE reading any upload bytes. In this one-shot exercise
    // even a rejection may have cost the fallback. No rearm or retry.
    template<class Work>
    bool upload(Work work) {
        State expected=state.load();
        if ((expected!=State::Fresh && expected!=State::UpdateOnly) ||
            !state.compare_exchange_strong(expected,State::Sealed)) return false;
        work();
        return true; // job ran, not a staging receipt
    }
};
}
