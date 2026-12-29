#pragma once
// Hx1: one synthetic endpoint, one selection attempt, one serialized event loop.
// The trusted exercise runner, not this peer, owns intent, ordering and chat.
#include "../firmware/communication/mock.hpp"
#include "../firmware/display/face.hpp"
#include <cassert>
#include <future>
#include <string_view>
#ifdef NDEBUG
#error Hx1 requires active fixture assertions
#endif

namespace hx {
using namespace vox;
using namespace std::chrono_literals;

struct Local {
    std::string_view owner="owner-1",thread="actuarius-demo",endpoint="vox-1";
    unsigned generation=1;
    bool online=true,visible=true,approved=true;
    bool ready() const {
        return owner=="owner-1" && thread=="actuarius-demo" && endpoint=="vox-1" &&
               generation==1 && online && visible && approved;
    }
};

// Borrow the caller's persistent state for one word. The pipe peer keeps
// its real Endpoint; local playback checks supply only an in-memory source.
template<class Device>
bool voiceOff(const Device& vox) { return !vox.listening() && !vox.playing(); }

template<class Device>
const char* command(std::string_view line,const std::string_view& fault,
                    Local& local,Device& vox,bool& refused) {
    if(line=="state")
        return refused || vox.blocked() ? "blocked" : vox.active() ? "active" : "idle";
    if(line=="stop") {
        const bool quiet=vox.stop(fault);
        refused=!quiet;
        return quiet ? "idle" : "blocked";
    }
    if(!refused) {
        if(line=="probe" && vox.probe()) return "ready";
        if(line=="retire" && vox.retire(fault)) return "quiet";
        if(line=="take") {
            if(fault=="lost") local.online=false;
            if(fault=="replaced") ++local.generation;
            if(fault=="revoked") local.approved=false;
            if(vox.take(local)) {
                assert(hx::voiceOff(vox));
                return "taken";
            }
        }
    }
    // Wrong role, duplicate or out of order: consume this attempt.
    vox.stop(fault);
    refused=true;
    return "blocked";
}

// One generated partial block, never an audio device.
struct Input final : CapturePort {
    bool consent=false;
    CaptureBlock buffered{};
    bool allowed() const override { return consent; }
    bool begin() override { return consent; }
    bool frame(uint32_t n,const CaptureBlock& b) override {
        if(n || !consent) return false;
        buffered=b;
        return true;
    }
    bool finish(uint32_t count) override { return count==1 && consent; }
    void abort() override { buffered.fill(0); }
};

struct Driver final : Meter {
    bool confirmed=true;
    void play(const Block& block) override {
        Meter::play(block);
        confirmed=false;
    }
    // silence() vetoes output immediately. Driver confirmation is a
    // separate synthetic observation, not inferred from zero samples.
    bool drained() const override { return confirmed; }
};

struct Indicator {
    Color dot=0;
    void span(int x,int y,int n,Color c) {
        if(y==30 && x<=120 && x+n>120) dot=c;
    }
};

enum class Phase { Source, Standby, Ready, Selected, Fenced, Blocked, Stopped };

class Endpoint {
    Local local;
    Phase phase;
    Input input;
    Capture16 gate{input,MicSlot::Left};
    Driver speaker;
    Mock adapter;
    Vox device{adapter,speaker,&gate};
    // Deterministic late worker completion, not a thread or inference.
    std::promise<Block> completion;
    std::future<Block> pending;
    bool guardRequired=false,drainSeen=false,failedCleanup=false;
    uint32_t drainedAt=0;
    Ticket ticket=0;
    uint64_t epoch=0;

    bool clean(uint32_t now) const {
        return !gate.press() && !input.consent && input.buffered==CaptureBlock{} && !device.pending() &&
               !speaker.peak && speaker.drained() && !pending.valid() &&
               (!guardRequired || (drainSeen && now-drainedAt>=Capture16::settleMs));
    }
    void fence() {
        phase=Phase::Fenced; // first revoke handling; no callbacks during teardown
        input.consent=false;
        guardRequired=guardRequired || !speaker.drained();
        device.mute(true); // cancels capture, clears queue, silences the sink
        device.talk(false); // release only after abort: never dispatch a partial turn
        input.abort(); // discard even a completed buffer retained by the fixture
    }
    // Local elapsed ticks only. A worker result may be discarded, never
    // delivered, after the fence. Driver drain starts, not ends, the guard.
    void observe(uint32_t now,bool drained,bool workerDone) {
        assert(phase==Phase::Fenced);
        speaker.confirmed=drained;
        device.tick(now);
        if(!drained) drainSeen=false;
        else if(!drainSeen) { drainSeen=true; drainedAt=now; }
        if(workerDone && pending.valid()) {
            Block late{};
            late.fill(100);
            completion.set_value(late);
            assert(pending.wait_for(0s)==std::future_status::ready);
            pending.get(); // discard before acknowledging cleanup
        }
    }
public:
    explicit Endpoint(bool source,Local status={})
        :local(status),phase(source ? Phase::Source : Phase::Standby) {
        device.link(true);
        if(source && !local.ready()) phase=Phase::Blocked;
    }
    ~Endpoint() { fence(); }
    bool active() const {
        return (phase==Phase::Source || phase==Phase::Selected) && local.ready();
    }
    bool listening() const { return gate.ready(); }
    bool playing() const { return speaker.peak!=0; }
    bool probe() {
        if(phase!=Phase::Standby) return false;
        if(!local.ready()) { phase=Phase::Blocked; return false; }
        phase=Phase::Ready;
        return true;
    }
    // Only the trusted runner knows that the other peer has retired.
    bool take(Local current) {
        if(phase!=Phase::Ready) return false;
        local=current;
        if(!local.ready() || !clean(0)) { phase=Phase::Blocked; return false; }
        phase=Phase::Selected;
        return true; // text only
    }
    // Explicit local exercise inputs. None are accepted from the pipe.
    bool listen(bool consent,bool unmuted,bool listenerFree,bool shown) {
        if(!active() || !consent || !unmuted || !listenerFree || gate.press() || ticket) return false;
        input.consent=true;
        device.mute(false);
        device.talk(true);
        epoch=gate.press();
        Indicator panel;
        render(panel,device,0,0);
        if(!device.indicator(epoch,shown && panel.dot==rose)) {
            device.mute(true);
            device.talk(false);
            input.consent=false;
            return false;
        }
        Stereo16Bus data{};
        for(auto& row:data) row[0]=0x10000000;
        return device.micFrame(epoch,0,data);
    }
    // Prior admitted synthetic turn, not the location statement. The
    // local ticket is not a Relay ID. No chat or audio leaves this object.
    void priorTurn(bool playbackGrant) {
        assert(active() && listening() && input.buffered!=CaptureBlock{});
        ticket=device.endCandidate();
        assert(ticket && device.dispatch(ticket,playbackGrant));
        input.consent=false;
        pending=completion.get_future();
        Block sample{};
        sample.fill(2000);
        if(!playbackGrant) {
            assert(!device.frame(ticket,0,sample,0));
            return;
        }
        assert(device.frame(ticket,0,sample,0));
        device.tick(0);
        assert(playing() && device.frame(ticket,1,sample,0) && device.pending()==1);
    }
private:
    bool shutdown(std::string_view fault) {
        if(failedCleanup) return false; // no retry or late synthetic repair
        if(phase==Phase::Stopped) return true;
        const auto count=adapter.submissions;
        const auto played=speaker.blocks;
        fence();
        assert(!active() && !listening() && !playing() && !device.pending());
        assert(!listen(true,true,true,true) && !device.micFrame(epoch,1,{}));
        assert(!device.dispatch(ticket) && !device.frame(ticket,2,{},0));
        if(played) assert(!clean(0));
        // A late driver confirmation misses the same local cutoff by 1 ms.
        constexpr uint32_t cutoff=20+Capture16::settleMs;
        observe(10,!played,false);
        observe(fault=="guard" ? 21 : 20,fault!="drain",fault!="worker");
        if(played) assert(!clean(cutoff-1));
        device.tick(cutoff);
        assert(adapter.submissions==count && adapter.lastTurn==ticket && speaker.blocks==played);
        assert(!adapter.producing && !device.pending() && input.buffered==CaptureBlock{});
        const bool quiet=clean(cutoff);
        failedCleanup=!quiet;
        phase=quiet ? Phase::Stopped : Phase::Blocked;
        return quiet;
    }
public:
    bool retire(std::string_view fault) {
        return phase==Phase::Source && shutdown(fault);
    }
    bool stop(std::string_view fault="ok") { return shutdown(fault); }
    bool blocked() const { return phase==Phase::Blocked; }
};
}
