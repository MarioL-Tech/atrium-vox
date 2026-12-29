#pragma once
#include "../sim/conversation_playback.hpp"
#include "../sim/relay_turn.hpp"
#include <chrono>
#include <future>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace synthetic {
// One settled reply on one serialized fixture loop. The fixture binds the
// actual sink and a non-reused lifetime before Start. No endpoint or grant.
class PlaybackRetirement {
    using Result=vox::sim::VoiceDraft::Result;
    using Turn=vox::sim::RelayTurn;
public:
    struct Origin {
        const vox::Sink* sink;
        uint64_t lifetime;
        vox::Ticket ticket;
        vox::sim::VoiceGrant grant;
    };
    enum class Finding {
        None, NotStopped, NoEnd, Lost, WrongOrigin, NotIdle, Gap, Unknown,
        Interrupted, Busy, Guard, Uncollected, Pending, QuietNow
    };
    enum class Drain { Busy, Drained, Unknown };
private:
    vox::demo::Conversation& mode;
    const Turn& turn;
    const vox::CapturePort& input;
    const Origin original;
    vox::sim::ConversationPlayback playback;
    std::future<vox::Block> worker;
    bool stopped=false,discarded=false;
    std::optional<uint32_t> ended,drained;
    uint32_t last=0;
    Finding veto=Finding::None;

    bool sameOutput(const Origin& sample) const {
        const auto& a=original.grant;
        const auto& b=sample.grant;
        return original.sink==sample.sink && original.lifetime==sample.lifetime &&
               original.ticket==sample.ticket && a.installation==b.installation &&
               a.device==b.device && a.session==b.session && a.request==b.request &&
               a.pairing==b.pairing && a.stream==b.stream;
    }
    bool idle() const {
        return !input.allowed() && !mode.on() && !mode.epoch() && !mode.sending() &&
               !mode.candidate() && !mode.view().pending() && mode.view().state()==vox::State::Idle &&
               !turn.playbackTicket() && turn.stops()==1 && turn.state()==Turn::Phase::Complete;
    }
    bool ready() const {
        return worker.valid() && worker.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    }
public:
    PlaybackRetirement(vox::demo::Conversation& session,const Turn& text,
                       const vox::CapturePort& mic,const vox::sim::VoiceGrant& capture,
                       const Origin& source,bool privateReply,vox::sim::GrantWindow window,
                       std::future<vox::Block> work)
        :mode(session),turn(text),input(mic),original(source),
         playback(mode,source.ticket,capture,source.grant,privateReply,window),worker(std::move(work)) {
        if(!source.sink || !source.lifetime || !source.ticket || !worker.valid() ||
           turn.playbackTicket()!=source.ticket || turn.state()!=Turn::Phase::Complete ||
           turn.reply().empty() || turn.finalSnapshot().at("request_id")!=source.grant.request)
            throw std::invalid_argument("Expected a settled synthetic reply and its local output");
    }

    Result receive(const vox::sim::VoiceDraft::Json& event,uint32_t now) {
        // Only the bridge can attest the exact stream and contiguous frame count.
        // Late traffic still exercises the revoked bridge, never a new stream.
        auto result=playback.receive(event,now);
        if(!stopped && result==Result::End) ended=now;
        return result;
    }
    void stop(uint32_t now) {
        if(stopped) return;
        stopped=true;
        last=now;
        if(!ended || *ended>now) veto=Finding::NoEnd;
        else if(!mode.on() || turn.playbackTicket()!=original.ticket)
            veto=Finding::Lost;
        // Stop only this reply: interrupt and flush, never finish or cancel chat.
        mode.revokeLocal(original.ticket);
        playback.revoke();
    }
    bool discardWorker() {
        if(!stopped || !ready()) return false;
        worker.get(); // consume without ever submitting the late block
        discarded=true;
        return true;
    }

    // One fresh observation per synthetic ms through the guard. A quiet
    // result describes this sample only, not a transfer decision or latch.
    Finding observe(uint32_t now,const Origin& source,Drain driver) {
        if(!stopped) return Finding::NotStopped;
        if(veto!=Finding::None) return veto;
        if(!sameOutput(source)) return veto=Finding::WrongOrigin;
        if(!idle()) return veto=Finding::NotIdle;
        if(now<=last || (drained && now-last!=1)) return veto=Finding::Gap;
        last=now;
        if(driver==Drain::Unknown) return veto=Finding::Unknown;
        if(driver!=Drain::Drained || !original.sink->drained()) {
            if(drained) return veto=Finding::Interrupted;
            return Finding::Busy;
        }
        if(!drained) drained=now;
        if(now-*drained<vox::Capture16::settleMs) return Finding::Guard;
        if(!discarded) return ready() ? Finding::Uncollected : Finding::Pending;
        return Finding::QuietNow;
    }
    // Preserve the local explanation. No command handler parses it.
    std::string_view sample(uint32_t now,const Origin& source,Drain driver) {
        switch(observe(now,source,driver)) {
        case Finding::NotStopped: return "blocked: playback not stopped";
        case Finding::NoEnd: return "blocked: no matched End before Stop";
        case Finding::Lost: return "blocked: output already lost";
        case Finding::WrongOrigin: return "blocked: different output or lifetime";
        case Finding::NotIdle: return "blocked: source not idle";
        case Finding::Gap: return "blocked: observation gap";
        case Finding::Unknown: return "blocked: drain unknown";
        case Finding::Interrupted: return "blocked: guard interrupted";
        case Finding::Busy: return "blocked: waiting for original driver";
        case Finding::Guard: return "blocked: guard incomplete";
        case Finding::Uncollected: return "blocked: worker result not discarded";
        case Finding::Pending: return "blocked: worker pending";
        case Finding::QuietNow: return "locally quiet: prior End, driver guard complete, worker discarded, source idle";
        case Finding::None: break;
        }
        throw std::logic_error("No observation");
    }
};
}
