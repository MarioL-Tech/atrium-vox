#pragma once
#include "../firmware/audio/output.hpp"
#include <mbedtls/base64.h>
#include <nlohmann/json.hpp>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace vox::sim {
// Offline fixtures only. A trusted test harness supplies ONE pre-authorized
// binding, never inferred from an incoming event. Not a device credential.
struct VoiceGrant {
    std::string installation, device, session, request;
    uint64_t pairing, stream;
    bool capture=false, playback=false, privateSink=false;
};

class VoiceDraft {
public:
    using Json=nlohmann::json;
    enum class Direction { Capture, Playback };
    enum class Result { Ignore, Start, Frame, End, Stop, Fault };
private:
    enum class State { Ready, Open, Draining, Retired };
    const VoiceGrant grant;
    const bool playback;
    State state=State::Ready;
    uint64_t next=0;
    static constexpr uint64_t maxInt=9007199254740991ULL;

    static bool id(const std::string& value) {
        return !value.empty() && value.size()<=80 &&
            value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
                ==std::string::npos;
    }
    static bool number(const Json& event,const char* key) {
        if(!event.contains(key)) return false;
        const auto& n=event[key];
        return n.is_number_integer() && n>=0 && n<=maxInt;
    }
    static bool field(const Json& event,const char* key,const std::string& expected) {
        return event.contains(key) && event[key]==expected;
    }
public:
    // Binding only, not permission or stream state. Reject unrelated
    // callbacks before advancing deadlines on a live stream.
    bool matches(const Json& e) const {
        return e.is_object() && field(e,"v","atrium.voice.draft1") &&
            field(e,"installation_id",grant.installation) && field(e,"device_id",grant.device) &&
            field(e,"session_id",grant.session) && field(e,"request_id",grant.request) &&
            number(e,"pairing_generation") && e["pairing_generation"]==grant.pairing &&
            number(e,"stream_generation") && e["stream_generation"]==grant.stream &&
            e.contains("type") && e["type"].is_string();
    }
private:
    Result fault() { state=State::Retired; return Result::Fault; }

    // Reject whitespace, alternate alphabets and noncanonical padding bits.
    static bool decode(const std::string& audio,unsigned char* pcm,size_t bytes) {
        if(audio.size()!=4*((bytes+2)/3)) return false;
        size_t used=0;
        if(mbedtls_base64_decode(pcm,bytes,&used,
            reinterpret_cast<const unsigned char*>(audio.data()),audio.size()) || used!=bytes)
            return false;
        unsigned char encoded[1281];
        return !mbedtls_base64_encode(encoded,sizeof encoded,&used,pcm,bytes) &&
            audio==std::string_view(reinterpret_cast<const char*>(encoded),used);
    }
public:
    static bool validPayload(const std::string& audio,Direction direction) {
        unsigned char pcm[960];
        return decode(audio,pcm,direction==Direction::Playback ? 960 : 640);
    }
    static bool validReason(const Json& value) {
        for(auto reason:{"user","interrupted","expired","revoked","disconnected","invalid","overflow"})
            if(value==reason) return true;
        return false;
    }
    VoiceDraft(const VoiceGrant& trusted,Direction direction,bool privateReply=false)
        :grant(trusted),playback(direction==Direction::Playback) {
        if(!id(grant.installation) || !id(grant.device) || !id(grant.session) ||
           !id(grant.request) || !grant.pairing || grant.pairing>maxInt ||
           !grant.stream || grant.stream>maxInt ||
           (playback ? !grant.playback || (privateReply && !grant.privateSink) : !grant.capture))
            retire();
    }
    void retire() { state=State::Retired; }
    bool retired() const { return state==State::Retired; }

    template<class Consume>
    Result receivePlayback(const Json& event,Consume consume) {
        if(!playback) return Result::Ignore;
        return receive(event,[&](uint64_t seq,const unsigned char* data,size_t bytes) {
            Block block{};
            if(bytes!=block.size()*2 || seq>UINT32_MAX) return false;
            for(size_t i=0;i<block.size();++i) {
                int sample=data[2*i]+256*data[2*i+1];
                block[i]=int16_t(sample>=32768 ? sample-65536 : sample);
            }
            return consume(uint32_t(seq),block);
        });
    }

    // consume must synchronously consume/copy the temporary bytes. Stop or
    // fault requires the caller to flush immediately; End permits only drain.
    template<class Consume>
    Result receive(const Json& e,Consume consume) {
        if(retired() || !matches(e)) return Result::Ignore;
        const auto& type=e["type"];
        if(type==(playback ? "playback.stop" : "capture.abort")) {
            if(e.size()!=9 || !e.contains("reason")) return fault();
            if(!validReason(e["reason"])) return fault();
            retire();
            return Result::Stop;
        }
        if(state==State::Ready) {
            if(type!=(playback ? "playback.start" : "capture.start")) return Result::Ignore;
            if(e.size()!=9 || !field(e,"format",playback ?
                "pcm_s16le_24000_mono" : "pcm_s16le_16000_mono")) return fault();
            state=State::Open;
            return Result::Start;
        }
        if(state!=State::Open) return Result::Ignore;
        if(type==(playback ? "playback.end" : "capture.end")) {
            if(e.size()!=9 || !number(e,"frame_count") || e["frame_count"]!=next) return fault();
            state=playback ? State::Draining : State::Retired;
            return Result::End;
        }
        if(type!=(playback ? "playback.frame" : "capture.frame")) return Result::Ignore;
        if(e.size()!=10 || !number(e,"sequence") || !e.contains("audio") ||
           !e["audio"].is_string()) return fault();
        auto seq=e["sequence"].get<uint64_t>();
        if(seq<next) return Result::Ignore;
        unsigned char pcm[960];
        const size_t bytes=playback ? 960 : 640;
        if(seq!=next || next==maxInt || !decode(e["audio"].get_ref<const std::string&>(),pcm,bytes)
           || !consume(seq,pcm,bytes)) return fault();
        ++next;
        return Result::Frame;
    }
};
}
