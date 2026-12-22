// Desktop fixture only. The outer vector document is trusted test metadata.
// No input here authenticates a sender, creates a grant or reaches a device.
#include "../sim/relay_turn.hpp"
#include "../sim/voice_draft.hpp"
#include "voice_samples.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <set>

using namespace vox::sim;
using Json=RelayTurn::Json;
using View=std::string_view;

static bool id(const Json& e,const char* key) {
    if(!e.contains(key) || !e[key].is_string()) return false;
    const auto& s=e[key].get_ref<const std::string&>();
    return !s.empty() && s.size()<=80 &&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==s.npos;
}
static bool number(const Json& e,const char* key,uint64_t low,uint64_t high) {
    if(!e.contains(key) || !e[key].is_number_integer()) return false;
    // Signed -0 is valid for V1 frame sequence/count. Negative integers
    // convert above both profiles' maxima. Floats/exponents never qualify.
    auto n=e[key].get<uint64_t>();
    return low<=n && n<=high;
}
static bool textFrame(const Json& e,View channel) {
    if(e.at("v")!="atrium.draft1" || !id(e,"request_id")) return false;
    const auto& kind=e.at("type");
    if(channel=="private.request") {
        if(kind=="turn.get" || kind=="turn.cancel") return e.size()==3;
        return kind=="turn.submit" && e.size()==4 &&
               RelayTurn::validSubmission(e.at("message").get_ref<const std::string&>());
    }
    if(channel!="private.event") return false;
    if(kind=="turn.snapshot" && e.at("state")!="succeeded") {
        const auto& state=e.at("state");
        return e.size()==4 && (state=="running" || state=="cancelled" ||
                               state=="failed" || state=="interrupted");
    }
    if(kind!="turn.snapshot" && (kind!="turn.delta" || !number(e,"sequence",1,8192))) return false;
    const auto& value=e.at(kind=="turn.delta" ? "text" : "reply").get_ref<const std::string&>();
    return e.size()==5 && !value.empty() && value.size()<=8192;
}
static bool voiceFrame(const Json& e,View sender) {
    constexpr uint64_t maxInt=9007199254740991ULL;
    if((sender!="device" && sender!="relay") || e.at("v")!="atrium.voice.draft1") return false;
    for(auto key:{"installation_id","device_id","session_id","request_id"})
        if(!id(e,key)) return false;
    for(auto key:{"stream_generation","pairing_generation"})
        if(!number(e,key,1,maxInt)) return false;
    const auto& kind=e.at("type");
    if(kind=="capture.abort" || kind=="playback.stop")
        return e.size()==9 && VoiceDraft::validReason(e.at("reason"));
    bool play=sender=="relay";
    if(kind==(play ? "playback.start" : "capture.start"))
        return e.size()==9 && e.at("format")==(play ? "pcm_s16le_24000_mono" : "pcm_s16le_16000_mono");
    if(kind==(play ? "playback.end" : "capture.end"))
        return e.size()==9 && number(e,"frame_count",0,maxInt);
    return kind==(play ? "playback.frame" : "capture.frame") && e.size()==10 &&
           number(e,"sequence",0,maxInt) &&
           VoiceDraft::validPayload(e.at("audio").get_ref<const std::string&>(),
                    play ? VoiceDraft::Direction::Playback : VoiceDraft::Direction::Capture);
}

enum class Profile { Text, Voice };
static bool valid(View raw,Profile profile,View source) {
    const bool voice=profile==Profile::Voice;
    // The JSON library otherwise skips a BOM and treats a NUL as EOF.
    if(raw.size()>(voice ? 4096u : 65536u) || raw.substr(0,3)=="\xef\xbb\xbf" ||
       raw.find('\0')!=raw.npos) return false;
    using Event=Json::parse_event_t;
    struct Reject {};
    std::set<std::string> keys;
    try {
        auto check=[&](int depth,Event event,Json& value) {
            if(event==Event::array_start || (event==Event::object_start && depth!=0)) throw Reject{};
            if(event==Event::key && (keys.size()>=(voice ? 10u : 5u) ||
               !keys.insert(value.get_ref<const std::string&>()).second)) throw Reject{};
            return true;
        };
        auto e=Json::parse(raw.begin(),raw.end(),check);
        return e.is_object() && (voice ? voiceFrame(e,source) : textFrame(e,source));
    } catch(const Reject&) { return false; }
      catch(const Json::exception&) { return false; }
}

static Json read(const char* path) {
    std::ifstream input(path);
    return Json::parse(input);
}
static void compare(const Json& cases,Profile profile) {
    bool voice=profile==Profile::Voice;
    unsigned accepted=0,errors=0;
    for(const auto& item:cases) {
        std::string raw;
        if(item.contains("hex")) {
            auto hex=item.at("hex").get<std::string>();
            assert(hex.size()%2==0);
            for(size_t n=0;n<hex.size();n+=2)
                raw+=char(std::stoul(hex.substr(n,2),nullptr,16));
        } else raw=item.at("raw").get<std::string>();
        size_t pad=item.value("pad_to",size_t(0));
        if(pad>raw.size()) raw.resize(pad,' ');
        auto source=item.at(voice ? "sender" : "channel").get<std::string>();
        bool ok=valid(raw,profile,source);
        accepted+=ok;
        if(ok!=item.at("expected")) {
            ++errors;
            std::printf("Mismatch: %s\n",item.at("id").get_ref<const std::string&>().c_str());
        }
    }
    std::printf("%s: %zu cases, %u accepted, %u mismatches\n",
                voice ? "voice" : "text",cases.size(),accepted,errors);
    assert(!cases.empty() && !errors);
}

// Compare semantic objects, not serialization order or transport bytes.
static void parity(const Json& textCases,const Json& voiceCases) {
    auto present=[](const Json& cases,const Json& sample,const char* key,View channel) {
        for(const auto& item:cases) {
            if(item.at("expected")!=true || item.at(key)!=channel || !item.contains("raw")) continue;
            if(Json::parse(item.at("raw").get_ref<const std::string&>())==sample) return true;
        }
        return false;
    };
    auto text=read("tests/relay-draft1.json");
    RelayTurn turn(text[0].at("request_id"),text[0].at("message"));
    turn.submitSynthetic(1);
    assert(present(textCases,turn.lastRequest(),"channel","private.request"));
    assert(turn.receive(text[1]) && present(textCases,text[1],"channel","private.event"));
    turn.disconnected();
    assert(turn.requestSnapshot() && present(textCases,turn.lastRequest(),"channel","private.request"));
    assert(turn.receive(text[3]) && present(textCases,turn.finalSnapshot(),"channel","private.event"));
    auto voice=read("tests/voice-draft1.json");
    for(bool capture:{true,false}) {
        auto start=voice[0];
        if(capture) {
            start["type"]="capture.start";
            start["format"]="pcm_s16le_16000_mono";
        }
        auto end=synthetic::event(start,capture ? "capture.end" : "playback.end");
        end["frame_count"]=1;
        auto stop=voice[1];
        if(capture) {
            stop["type"]="capture.abort";
            stop["reason"]="interrupted";
        }
        auto sender=capture ? "device" : "relay";
        for(const auto& sample:{start,synthetic::frame(start,0,capture,!capture),end,stop}) {
            assert(valid(sample.dump(),Profile::Voice,sender));
            assert(present(voiceCases,sample,"sender",sender));
        }
    }
    std::puts("PASS: 4 text and 8 voice fixture objects match positive vectors");
}

static void regression() {
    auto text=read("tests/relay-draft1.json"),voice=read("tests/voice-draft1.json");
    for(unsigned i=0;i<text.size();++i)
        assert(valid(text[i].dump(),Profile::Text,i%2 ? "private.event" : "private.request"));
    for(auto& e:voice) assert(valid(e.dump(),Profile::Voice,"relay"));
    for(bool audio:{false,true}) {
        auto profile=audio ? Profile::Voice : Profile::Text;
        auto source=audio ? "relay" : "private.request";
        auto raw=audio ? voice[0].dump() : text[2].dump();
        auto limit=audio ? 4096u : 65536u;
        assert(!valid(raw,profile,audio ? "device" : "private.event"));
        for(auto prefix:{"\"request_id\":\"other\",","\"request_\\u0069d\":\"other\","})
            assert(!valid(std::string(raw).insert(1,prefix),profile,source));
        assert(!valid("\xef\xbb\xbf"+raw,profile,source));
        assert(!valid(raw+'\0'+raw,profile,source));
        assert(!valid(std::string(2000,'[')+raw+std::string(2000,']'),profile,source));
        raw.resize(limit,' ');
        assert(valid(raw,profile,source) && !valid(raw+" ",profile,source));
    }
    auto capture=voice[0];
    capture["type"]="capture.start";
    capture["format"]="pcm_s16le_16000_mono";
    auto impulse=synthetic::frame(capture,0,true);
    auto encoded=impulse.dump();
    const auto zero=encoded.find("\"sequence\":0");
    assert(zero!=encoded.npos);
    const auto value=zero+View("\"sequence\":").size();
    for(auto number:{"-0","0","0.0","0e0","-1","null","true","00","9007199254740992"}) {
        auto raw=std::string(encoded).replace(value,1,number);
        assert(valid(raw,Profile::Voice,"device")==(View(number)=="-0" || View(number)=="0"));
    }
    // Same decoded PCM length but a nonzero unused padding bit.
    auto& audio=impulse.at("audio").get_ref<std::string&>();
    assert(audio.substr(audio.size()-3)=="A==");
    audio[audio.size()-3]='B';
    assert(!valid(impulse.dump(),Profile::Voice,"device"));
    auto frame=voice[0];
    frame.erase("format");
    frame["type"]="playback.frame";
    frame["audio"]=std::string(1280,'A');
    frame["sequence"]=9007199254740991ULL;
    assert(valid(frame.dump(),Profile::Voice,"relay"));
    VoiceGrant grant{"fixture","vox-01","session-01","example-01",1,1,false,true,false};
    VoiceDraft stream(grant,VoiceDraft::Direction::Playback);
    auto never=[](auto,auto,auto){assert(false);return false;};
    assert(stream.receive(voice[0],never)==VoiceDraft::Result::Start);
    assert(stream.receive(frame,never)==VoiceDraft::Result::Fault);
    std::puts("PASS: raw boundaries, duplicate direction, structural vs stream checks");
}

int main(int argc,char** argv) {
    regression();
    if(argc==3) {
        auto text=read(argv[1]),voice=read(argv[2]);
        compare(text.at("frames"),Profile::Text);
        compare(voice.at("voice-frames"),Profile::Voice);
        parity(text.at("frames"),voice.at("voice-frames"));
    } else if(argc!=1) return 2;
}
