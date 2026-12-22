#pragma once
#include "conversation.hpp"
#include "voice_draft.hpp"
#include <optional>

namespace vox::sim {
// Offline bridge for ONE trusted candidate binding and a separately
// supplied grant. No speech or incoming JSON can construct a grant.
class ConversationPlayback {
    using Result=VoiceDraft::Result;
    demo::Conversation& mode;
    const Ticket ticket;
    VoiceDraft output;
    // Synthetic common clock only. Not a network timestamp.
    const std::optional<GrantWindow> window;
    bool started=false,draining=false;

    void cancel() {
        output.retire();
        if(started) mode.revokeLocal(ticket);
        started=draining=false;
    }
    // Local mute/stop can retire the ticket without a network event.
    // Check ownership before using a delayed callback's clock.
    bool current(uint32_t now) {
        if((window && !window->remaining(now)) ||
           (started && (mode.reply!=ticket || !mode.granted || !mode.check(now)))) {
            cancel();
            return false;
        }
        return true;
    }
public:
    ConversationPlayback(demo::Conversation& conversation,Ticket id,
                         const VoiceGrant& candidate,const VoiceGrant& grant,
                         bool privateReply,std::optional<GrantWindow> expires=std::nullopt)
        :mode(conversation),ticket(id),output(grant,VoiceDraft::Direction::Playback),window(expires) {
        // Match the independently bound local capture session and request.
        // Capture and playback stream generations are direction-specific.
        if(!id || !candidate.capture || privateReply || grant.privateSink ||
           candidate.installation!=grant.installation || candidate.device!=grant.device ||
           candidate.session!=grant.session || candidate.pairing!=grant.pairing ||
           candidate.request!=grant.request) output.retire();
    }
    ConversationPlayback(const ConversationPlayback&)=delete;
    ~ConversationPlayback() { cancel(); }
    // For fixture trace isolation only. receive() still checks authority.
    bool matches(const VoiceDraft::Json& event) const { return output.matches(event); }
    Result receive(const VoiceDraft::Json& event,uint32_t now) {
        if(!output.matches(event) || !current(now)) return Result::Ignore;
        auto result=output.receivePlayback(event,[&](uint32_t seq,const Block& block) {
            return started && mode.playback(ticket,seq,block,now);
        });
        if(result==Result::Start) {
            if(!mode.startLocal(ticket,false,now,window ? window->remaining(now) : 0)) {
                output.retire();
                return Result::Ignore;
            }
            started=true;
        } else if(result==Result::End) draining=true;
        else if(result==Result::Stop || result==Result::Fault) cancel();
        return result;
    }
    void revoke() { cancel(); }
    // Local event loop calls mode.tick first. The last queued frame is
    // consumed before completion; the mic still waits for driver drain.
    bool finish(uint32_t now) {
        if(!current(now) || !draining || !mode.complete(ticket,now,true)) return false;
        output.retire();
        started=draining=false;
        return true;
    }
};
}
