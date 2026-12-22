#pragma once
#include "../firmware/src/vox.hpp"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace vox::sim {
// Desktop-only, one synthetic utterance. This models the trusted transcript
// submitter, not a second submit by a device when Relay runs STT.
class RelayTurn final : public Adapter {
public:
    using Json=nlohmann::json;
    enum class Phase { Ready, Streaming, NeedSnapshot, Waiting, Complete, Revoked };
private:
    const std::string request;
    std::string transcript, preview;
    Json terminal;
    Phase phase=Phase::Ready;
    uint64_t next=1;
    Ticket output=0;
    Json outbound;
    unsigned submitted=0,stopped=0,reads=0;

    static bool validText(const std::string& value,size_t limit) {
        if(value.empty() || value.size()>limit) return false;
        // The JSON encoder in strict mode also checks UTF-8 for local input.
        try { (void)Json(value).dump(); }
        catch(const Json::type_error&) { return false; }
        return true;
    }
    // Match the reference reader's Unicode whitespace test on validated
    // UTF-8. Never trim before measuring bytes or change submitted text.
    static bool nonblank(std::string_view text) {
        while(!text.empty()) {
            unsigned char c=text.front();
            if((c>=9 && c<=13) || (c>=28 && c<=32)) {
                text.remove_prefix(1);
                continue;
            }
            if(c<128) return true;
            const auto before=text.size();
            for(std::string_view space:{"\u0085","\u00a0","\u1680","\u2000","\u2001","\u2002",
                "\u2003","\u2004","\u2005","\u2006","\u2007","\u2008","\u2009","\u200a",
                "\u2028","\u2029","\u202f","\u205f","\u3000"}) {
                if(text.substr(0,space.size())==space) {
                    text.remove_prefix(space.size());
                    break;
                }
            }
            if(text.size()==before) return true;
        }
        return false;
    }
    Json envelope(const char* type) const {
        return {{"v","atrium.draft1"},{"type",type},{"request_id",request}};
    }
    void recover() {
        output=0;
        preview.clear();
        phase=Phase::NeedSnapshot;
    }
public:
    static bool validSubmission(const std::string& value) {
        return validText(value,2048) && nonblank(value);
    }
    RelayTurn(std::string id,std::string message)
        : request(std::move(id)),transcript(std::move(message)) {
        if(request.empty() || request.size()>80 ||
           request.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
              !=std::string::npos || !validSubmission(transcript))
            throw std::invalid_argument("Invalid synthetic turn");
    }
    Phase state() const { return phase; }
    const std::string& provisional() const { return preview; }
    const Json& finalSnapshot() const { return terminal; }
    const std::string& reply() const {
        static const std::string empty;
        return terminal.contains("reply") ? terminal.at("reply").get_ref<const std::string&>() : empty;
    }
    unsigned submissions() const { return submitted; }
    unsigned snapshotRequests() const { return reads; }
    unsigned stops() const { return stopped; }
    Ticket playbackTicket() const { return output; }
    const Json& lastRequest() const { return outbound; }

    // Local reader authority loss, not a wire event or turn.cancel.
    // The owner of a queued speaker must also interrupt that sink.
    void revoke() {
        phase=Phase::Revoked;
        output=0;
        transcript.clear();
        preview.clear();
        terminal=nullptr;
        outbound=nullptr;
    }

    Binding submitSynthetic(Ticket id) override {
        if(!id || phase!=Phase::Ready) throw std::logic_error("Use a fresh turn per utterance");
        outbound=envelope("turn.submit");
        outbound["message"]=std::move(transcript);
        ++submitted;
        output=id;
        phase=Phase::Streaming;
        return {};
    }
    void stopOutput(Ticket id) override {
        if(id && id==output) {
            output=0;
            ++stopped;
        }
    }
    void disconnected() override {
        output=0;
        if(phase==Phase::Streaming || phase==Phase::Waiting) recover();
    }
    bool requestSnapshot() {
        if(phase!=Phase::NeedSnapshot) return false;
        outbound=envelope("turn.get");
        ++reads;
        phase=Phase::Waiting;
        return true;
    }
    // Local ticket and PCM are deliberately NOT part of the text protocol.
    bool audio(Vox& device,std::string_view id,Ticket ticket,uint32_t sequence,
               const Block& block,uint32_t now) {
        return output && output==ticket && id==request && device.frame(ticket,sequence,block,now);
    }
    // A lifecycle reader for trusted, already decoded fixtures. No
    // callbacks to the audio sink: a text event can never start playback.
    bool receive(const Json& event) {
        if((phase!=Phase::Streaming && phase!=Phase::Waiting) || !event.is_object() ||
           !event.contains("v") || event["v"]!="atrium.draft1" ||
           !event.contains("request_id") || event["request_id"]!=request ||
           !event.contains("type")) return false;
        if(event["type"]=="turn.snapshot") {
            if(!event.contains("state")) return false;
            const auto& state=event["state"];
            if(state=="succeeded") {
                if(event.size()!=5 || !event.contains("reply") || !event["reply"].is_string() ||
                   !validText(event["reply"].get_ref<const std::string&>(),8192)) return false;
            } else {
                if(event.size()!=4 || (state!="cancelled" && state!="failed" &&
                   state!="interrupted")) return false;
                output=0;
            }
            terminal=event;
            preview.clear();
            phase=Phase::Complete;
            return true;
        }
        if(phase!=Phase::Streaming || event["type"]!="turn.delta" || event.size()!=5 ||
           !event.contains("sequence") || !event["sequence"].is_number_integer() ||
           !event.contains("text") || !event["text"].is_string()) return false;
        auto seq=event["sequence"].get<uint64_t>();
        if(seq<next || seq>8192) return false;
        const auto& text=event["text"].get_ref<const std::string&>();
        if(seq!=next || !validText(text,8192-preview.size())) {
            recover();
            return false;
        }
        preview+=text;
        ++next;
        return true;
    }
};
}
