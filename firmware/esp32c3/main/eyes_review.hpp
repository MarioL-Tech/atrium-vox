#pragma once
#include "gc9a01.hpp"
#include <array>
#include <atomic>

namespace vox::eyes {
// Private, review-only. Neither a Studio session nor an OTA receipt is an
// approval. The trusted owner adapter must bind the entire review to one
// explicit static Idle(0) action, with a local monotonic issue time.
using Digest=std::array<uint8_t,32>;
struct Image {
    uint32_t length=0;
    Digest digest{};
    bool operator==(const Image& other) const {
        return length==other.length && digest==other.digest;
    }
};
struct Layout {
    uint32_t running=0,selected=0;
    std::array<uint32_t,2> sequence{}; // indexed by slot, not metadata sector
    bool valid() const {
        const auto a=sequence[0], b=sequence[1];
        return a && b && a!=UINT32_MAX && b!=UINT32_MAX && a%2==1 && b%2==0 &&
               running==selected && running==(a>b ? 0x10000u : 0x200000u);
    }
    bool operator==(const Layout& other) const {
        return running==other.running && selected==other.selected && sequence==other.sequence;
    }
};
struct Snapshot {
    Layout layout;
    std::array<Image,2> images{};
    bool operator==(const Snapshot& other) const {
        return layout==other.layout && images==other.images;
    }
};
struct Review {
    std::array<uint8_t,16> boot{};
    Snapshot snapshot;
    int64_t readyUs=-1;
    bool operator==(const Review& other) const {
        return boot==other.boot && snapshot==other.snapshot && readyUs==other.readyUs;
    }
};
struct IdleOnce {
    Review reviewed;
    int64_t issuedUs=-1;
};
void offer(const Review&,bool (*activate)());
bool consumeOwnerAction(IdleOnce&);

template<class Bus,class Board>
class Candidate {
    enum class State : unsigned { Cold, Checking, Ready, Display, UpdateOnly, Sealed };
    std::atomic<State> state{State::Cold};
    Bus& bus;
    Board& board;
    Review review;
    // At 4 MHz each byte costs at least two us. Include every wait and
    // every window so even the last handoff before Display On must leave
    // room for the full seed, two-second hold, both opcodes and sleep.
    static constexpr int64_t minimumUs() {
        int64_t us=(20+20+150+2000+150)*1000 + 2*(30*(11+240*8*2)+2);
        for (const auto& entry:gc9a01::reference)
            us+=2*(1+entry.count)+1000*entry.delayMs;
        return us;
    }
    int64_t last=-1,issued=-1,remaining=minimumUs();
    bool failed=false,selected=false;
    GC9A01<Candidate,true,ReferenceFrame::IdleFace> panel;

    bool measure(Snapshot& out) {
        Layout after;
        return board.stable() && board.layout(out.layout) && out.layout.valid() &&
               board.image(0,out.images[0]) && board.image(1,out.images[1]) &&
               board.layout(after) && after==out.layout && board.stable();
    }
    bool sample() {
        const auto now=board.nowUs();
        if (now<0 || now<last) return false;
        last=now;
        return true;
    }

    // Only the static renderer has this guarded bus. A handoff is not a
    // physical cutoff: neither an in-flight SPI call nor sleep is preempted.
    friend class GC9A01<Candidate,true,ReferenceFrame::IdleFace>;
    bool current() {
        if (failed || !board.stable() || !sample() || last-issued>=5000000-remaining)
            failed=true;
        return !failed;
    }
    bool open() { return current() && last-issued<2000000 && bus.open(); }
    bool select(bool active) {
        if (active && !current()) return false;
        if (!active && !selected) return true;
        selected=active;
        return bus.select(active);
    }
    bool reset(bool active) { return current() && bus.reset(active); }
    bool data(bool active) { return current() && bus.data(active); }
    bool write(const uint8_t* bytes,size_t size) {
        const auto cost=2*int64_t(size);
        if (size>64 || cost>remaining || !current() || !bus.write(bytes,size)) return false;
        remaining-=cost;
        return true;
    }
    void delayMs(unsigned ms) {
        const int64_t duration=int64_t(ms)*1000;
        if (!current() || duration>remaining) { failed=true; return; }
        const auto before=last;
        bus.delayMs(ms);
        remaining-=duration;
        if (!current() || last-before<duration) failed=true;
    }
    bool close() { return bus.close() && current() && remaining==0; }

public:
    Candidate(Bus& sink,Board& platform):bus(sink),board(platform),panel(*this) {}

    // Called on the application task after local health, never a drawing
    // path. No persistent armed flag, queued request or reboot replay.
    void prepare(bool (*activate)()) {
        State expected=State::Cold;
        if (!state.compare_exchange_strong(expected,State::Checking)) return;
        if (!sample() || !measure(review.snapshot) || !board.nonce(review.boot) ||
            review.boot==decltype(review.boot){} || !board.stable() || !sample()) {
            state.store(State::UpdateOnly);
            return;
        }
        review.readyUs=last;
        state.store(State::Ready);
        board.offer(review,activate);
    }

    // Called only for a new owner gesture on the same task. Even a denied
    // or expired attempt spends this boot's opportunity before touching SPI.
    bool activate() {
        State expected=State::Ready;
        if (!state.compare_exchange_strong(expected,State::Display)) return false;
        IdleOnce action;
        Snapshot live;
        if (!board.consume(action) || !(action.reviewed==review) ||
            action.issuedUs<review.readyUs || !sample() || action.issuedUs>last ||
            last-action.issuedUs>=2000000 || !measure(live) || !(live==review.snapshot) ||
            !sample() || last-action.issuedUs>=2000000) {
            state.store(State::UpdateOnly);
            return false;
        }
        issued=action.issuedUs;
        const bool ok=panel.showOnce();
        state.store(ok ? State::UpdateOnly : State::Sealed);
        return ok;
    }

    // Reserve before any OTA body read. Never reopen on rejection, partial
    // write, selection, lost reply or cleanup uncertainty in this boot.
    bool beginUpdate() {
        auto expected=state.load();
        if (expected!=State::Cold && expected!=State::Ready && expected!=State::UpdateOnly)
            return false;
        return state.compare_exchange_strong(expected,State::Sealed);
    }
};
}
