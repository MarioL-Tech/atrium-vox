#pragma once
#include "conversation.hpp"
#include "voice_draft.hpp"
#include <optional>

namespace vox::sim {
// Offline endpoint mapping for HF1, not a wire message. A single event loop
// owns this snapshot and supplies the current trusted scope at admission.
// The local gate independently checks age from the actual capture endpoint.
class Candidate {
    demo::Conversation& mode;
    const Ticket ticket;
    const VoiceGrant binding;
    const std::optional<uint32_t> grantUntil;
public:
    Candidate(demo::Conversation& device,const VoiceGrant& capture,
              std::optional<uint32_t> expires)
        :mode(device),ticket(device.candidate()),binding(capture),grantUntil(expires) {}
    Candidate(const Candidate&)=delete;

    bool resolve(Ticket id,const VoiceGrant& current,demo::Context context,uint32_t now) {
        if(!ticket || id!=ticket || mode.candidate()!=ticket) return false;
        if(!grantUntil || now>=*grantUntil || !current.capture ||
           VoiceDraft(binding,VoiceDraft::Direction::Capture).retired() ||
           current.installation!=binding.installation || current.device!=binding.device ||
           current.session!=binding.session || current.request!=binding.request ||
           current.pairing!=binding.pairing || current.stream!=binding.stream) {
            mode.stop();
            return false;
        }
        // decide consumes before dispatch. The mock adapter represents
        // Relay's single admission, never an additional device-side send.
        return mode.decide(id,context,now);
    }
};
}
