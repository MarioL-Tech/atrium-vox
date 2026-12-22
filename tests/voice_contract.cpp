#include "../sim/voice_draft.hpp"
#include "../sim/conversation_playback.hpp"
#include "../firmware/communication/mock.hpp"
#include "../firmware/audio/activity16.hpp"
#include "../sim/relay_turn.hpp"
#include "../sim/audio_routes.hpp"
#include "bus_probe.hpp"
#include "voice_samples.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

using namespace vox;
using namespace vox::sim;
using Json=VoiceDraft::Json;
using Result=VoiceDraft::Result;
using Direction=VoiceDraft::Direction;

// Trusted test configuration, independent of the received message.
static const VoiceGrant endpoint{"fixture","vox-01","session-01","example-01",1,1,true,true,false};

using synthetic::event;
using synthetic::frame;
static bool unexpected(uint64_t,const unsigned char*,size_t) {
    assert(false && "unexpected audio delivery");
    return false;
}

// Round-trip the converter's actual bytes through the offline JSON reader.
struct CaptureFixture final : CapturePort {
    VoiceDraft input{endpoint,Direction::Capture};
    Json start;
    unsigned frames=0;
    bool expectImpulse=false;
    bool allowed() const override { return !input.retired(); }
    bool begin() override { return input.receive(start,unexpected)==Result::Start; }
    bool frame(uint32_t n,const CaptureBlock& pcm) override {
        auto f=event(start,"capture.frame");
        f["sequence"]=n;
        unsigned char encoded[857];
        size_t used=0;
        if(mbedtls_base64_encode(encoded,sizeof encoded,&used,pcm.data(),pcm.size())) return false;
        f["audio"]=std::string(reinterpret_cast<char*>(encoded),used);
        if(expectImpulse) assert(f==::frame(start,0,true));
        return input.receive(f,[&](uint64_t seq,const unsigned char* data,size_t bytes) {
            if(seq!=frames || bytes!=pcm.size() || !std::equal(pcm.begin(),pcm.end(),data)) return false;
            ++frames;
            return true;
        })==Result::Frame;
    }
    bool finish(uint32_t count) override {
        auto end=event(start,"capture.end");
        end["frame_count"]=count;
        if(input.receive(end,unexpected)!=Result::End) return false;
        return input.receive(end,unexpected)==Result::Ignore;
    }
    void abort() override {
        auto msg=event(start,"capture.abort");
        msg["reason"]="interrupted";
        assert(input.receive(msg,unexpected)==Result::Stop);
    }
};

static void filteredCapture(const Json& start) {
    CaptureFixture receiver;
    receiver.start=start;
    Activity16 filter(receiver);
    Capture16 mic(filter,MicSlot::Right);
    RelayTurn turn("example-01","Synthetic transcript");
    BusProbe sink;
    Vox device(turn,sink,&mic);
    device.link(true);
    device.mute(false);
    device.talk(true);
    assert(device.indicator(mic.press(),true));
    for(unsigned n=0;n<6;++n) assert(device.micFrame(mic.press(),n,{}));
    device.talk(false);
    assert(!turn.submissions() && !receiver.frames && !receiver.input.retired());
    device.talk(true);
    assert(device.indicator(mic.press(),true));
    for(unsigned n=0;n<10;++n) assert(device.micFrame(mic.press(),n,{}));
    Stereo16Bus data{};
    for(unsigned i=0;i<data.size();++i)
        data[i][1]=(i/20)%2 ? 0x10000000 : 0xf0000000;
    assert(device.micFrame(mic.press(),10,data) && !receiver.frames);
    assert(device.micFrame(mic.press(),11,data) && receiver.frames==3);
    assert(device.micFrame(mic.press(),12,{}));
    device.talk(false);
    assert(receiver.frames==4 && receiver.input.retired() && turn.submissions()==1);
}

struct Fixture {
    RelayTurn turn{"example-01","Synthetic transcript"};
    BusProbe sink;
    CaptureFixture receiver;
    Capture16 mic{receiver,MicSlot::Right};
    Vox device{turn,sink,&mic};
    VoiceDraft output{endpoint,Direction::Playback};
    Ticket ticket=0;
    bool draining=false;

    Fixture() {
        device.link(true);
        device.mute(false);
    }
    void capture(const Json& start) {
        receiver.start=start;
        receiver.expectImpulse=true;
        device.talk(true);
        assert(device.state()==State::Listening);
        assert(device.indicator(mic.press(),true));
        Stereo16Bus data{};
        data[0]={0x7fffff00,0x80000000};
        assert(device.micFrame(mic.press(),0,data));
        assert(receiver.frames==1);
        // Only a valid capture end releases the one synthetic transcript.
        device.talk(false);
        assert(receiver.input.retired() && !mic.ready());
        ticket=turn.playbackTicket();
        assert(ticket && turn.submissions()==1 && turn.lastRequest()["request_id"]==endpoint.request);
    }
    Result send(const Json& e) {
        if(!ticket || turn.playbackTicket()!=ticket) output.retire();
        auto result=output.receivePlayback(e,[&](uint32_t seq,const Block& block) {
            return turn.audio(device,endpoint.request,ticket,seq,block,0);
        });
        if(result==Result::Fault || result==Result::Stop) device.interrupt();
        if(result==Result::End) draining=true;
        return result;
    }
    void tick(uint32_t now) {
        device.tick(now);
        if(draining && !device.pending()) {
            output.retire();
            device.finished(ticket);
        }
    }
};

// A persistent session grant is distinct from any one completed capture.
// The fixture only counts samples; no text submission until a decision.
struct Room : CapturePort {
    unsigned frames=0;
    bool allowed() const override { return true; }
    bool begin() override { frames=0; return true; }
    bool frame(uint32_t n,const CaptureBlock&) override { return n==frames++; }
    bool finish(uint32_t n) override { return n==frames; }
    void abort() override {}
};

static void contextualPlayback(const Json& start,const Json& stop) {
    using demo::Context;
    using demo::Conversation;
    for(int test=0;test<12;++test) {
        Room room;
        Meter speaker;
        RelayTurn text(endpoint.request,"Synthetic question");
        Conversation mode(text,speaker,room);
        mode.link(true);
        mode.mute(false);
        assert(mode.ownerEnable(0));
        auto epoch=mode.epoch();
        assert(mode.visible(epoch,true,0));
        Stereo16Bus data{};
        for(unsigned i=0;i<data.size();++i)
            data[i][0]=(i/20)%2 ? 0x10000000 : 0xf0000000;
        uint32_t now=0;
        for(unsigned i=0;i<12+Conversation::endBlocks;++i) {
            now+=20;
            assert(mode.frame(epoch,i,i<12 ? data : Stereo16Bus{},now));
        }
        auto id=mode.candidate();
        assert(id && !text.submissions());
        Context intent=test==0 ? Context::Uncertain : test==1 ? Context::TextOnly : Context::SpokenAnswer;
        assert(mode.decide(id,intent,now));
        assert(text.submissions()==(test==0 ? 0u : 1u));
        auto grant=endpoint;
        grant.capture=false;
        if(test==2) grant.playback=false;
        if(test==3) grant.privateSink=true;
        if(test==4) grant.session="another";
        if(test==5) grant.request="earlier";
        ConversationPlayback out(mode,id,endpoint,grant,test==6);
        auto msg=start;
        msg["session_id"]=grant.session;
        msg["request_id"]=grant.request;
        if(test<=6) {
            assert(out.receive(msg,now)==Result::Ignore);
            assert(out.receive(frame(msg,0),now)==Result::Ignore);
            assert(!mode.view().pending() && !speaker.blocks);
            continue;
        }
        assert(out.receive(frame(start,0),now)==Result::Ignore);
        assert(out.receive(start,now)==Result::Start);
        assert(out.receive(frame(start,0),now)==Result::Frame);
        assert(mode.view().pending()==1);
        auto end=event(start,"playback.end");
        end["frame_count"]=1;
        if(test==7) {
            assert(out.receive(end,now)==Result::End && !out.finish(now));
            mode.tick(now);
            assert(out.finish(now) && speaker.blocks==1 && speaker.peak==0);
            assert(mode.view().state()==State::Settling);
        } else {
            if(test==8) out.revoke();
            if(test==9) assert(out.receive(stop,now)==Result::Stop);
            if(test==10) assert(out.receive(frame(start,2),now)==Result::Fault);
            if(test==11) {
                assert(out.receive(end,now)==Result::End);
                out.revoke();
            }
            mode.tick(now);
            assert(!mode.on() && !mode.view().pending() && !speaker.blocks && text.stops()==1);
            assert(text.submissions()==1 && text.state()==RelayTurn::Phase::Streaming);
        }
        assert(out.receive(start,now)==Result::Ignore && out.receive(frame(start,1),now)==Result::Ignore);
    }
    std::puts("PASS: conversation context + separate one-reply stream, private output, revoke and drain");
}

// Join the existing desktop fixtures without making the text reader
// responsible for playback. No route or permission is read from the text.
static void headphoneTrace(const Json& capture,const Json& start,const Json& messages) {
    using Out=AudioRoutes::Output;
    enum Path { Stop, Lost, Unverified, MissingGrant };
    for(auto path:{Stop,Lost,Unverified,MissingGrant}) {
        struct Routed : AudioRoutes {
            RelayTurn text{endpoint.request,"Synthetic private question"};
            Binding submitSynthetic(Ticket id) override {
                text.submitSynthetic(id);
                return AudioRoutes::submitSynthetic(id);
            }
            void stopOutput(Ticket id) override {
                text.stopOutput(id);
                AudioRoutes::stopOutput(id);
            }
            void disconnected() override {
                text.disconnected();
                AudioRoutes::disconnected();
            }
        } routes;
        Meter local,headphones;
        Output queue(headphones);
        CaptureFixture receiver;
        receiver.start=capture;
        Capture16 mic(receiver,MicSlot::Right);
        Vox device(routes,local,&mic);
        device.link(true);
        device.mute(false);
        routes.setPrivate(device,true);
        assert(routes.select(device,"Sprich über meine Kopfhörer"));
        if(path==Unverified) routes.available(device,Out::Headphones,false);
        device.talk(true);
        assert(device.indicator(mic.press(),true));
        Stereo16Bus data{};
        data[0][1]=0x80000000;
        assert(device.micFrame(mic.press(),0,data));
        device.talk(false);
        auto& text=routes.text;
        assert(receiver.frames==1 && receiver.input.retired() && text.submissions()==1);
        assert(device.route()==Destination::Here && device.silentReaction());
        assert(routes.current==(path==Unverified ? Out::Text : Out::Headphones));
        assert(text.receive(messages.at(1)) && !text.receive(messages.at(1)));
        auto ticket=text.playbackTicket();
        assert(ticket && !text.audio(device,endpoint.request,ticket,0,{},0));

        VoiceGrant destination{"fixture","headphones-01","session-02",endpoint.request,
                               1,2,false,path!=MissingGrant,path!=Unverified};
        VoiceDraft remote(destination,Direction::Playback,true);
        auto routed=start;
        routed["device_id"]=destination.device;
        routed["session_id"]=destination.session;
        routed["stream_generation"]=destination.stream;
        auto send=[&](const Json& e) {
            auto result=remote.receivePlayback(e,[&](uint32_t n,const Block& b) {
                return queue.push(n,b,100);
            });
            if(result==Result::Stop || result==Result::Fault) queue.stop();
            return result;
        };
        bool allowed=path==Stop || path==Lost;
        assert(send(start)==Result::Ignore);
        if(allowed) {
            assert(send(routed)==Result::Start);
            assert(send(frame(routed,0))==Result::Frame);
            assert(send(frame(routed,1))==Result::Frame);
            assert(queue.play(100,false,100) && headphones.peak && queue.pending()==1);
            if(path==Stop) {
                auto stop=event(routed,"playback.stop");
                stop["reason"]="user";
                assert(send(stop)==Result::Stop && send(stop)==Result::Ignore);
            } else {
                routes.available(device,Out::Headphones,false);
                remote.retire();
                queue.stop();
            }
        } else assert(send(routed)==Result::Ignore);
        assert(!headphones.peak && !queue.pending() && !local.blocks);
        device.link(false);
        device.link(true);
        routes.available(device,Out::Headphones,true);
        assert(text.requestSnapshot() && text.lastRequest()==messages.at(2));
        assert(text.receive(messages.at(3)) && !text.receive(messages.at(3)));
        assert(text.reply()==messages.at(3).at("reply") && text.submissions()==1);
        assert(send(routed)==Result::Ignore && send(frame(routed,2))==Result::Ignore);
        assert(!queue.play(140,false,100) && headphones.blocks==unsigned(allowed));
        assert(!device.frame(ticket,0,{},140) && !device.pending() && !local.blocks);
    }
    std::puts("PASS: synthetic headphone stop/loss, private denial and one silent text recovery");
}

int main() {
    std::ifstream file("tests/voice-draft1.json"),text("tests/relay-draft1.json");
    const auto fixture=Json::parse(file);
    const auto start=fixture.at(0),stop=fixture.at(1);
    auto capture=event(start,"capture.start");
    contextualPlayback(start,stop);
    capture["format"]="pcm_s16le_16000_mono";
    const auto messages=Json::parse(text);
    headphoneTrace(capture,start,messages);
    filteredCapture(capture);
    Fixture muted;
    muted.receiver.start=capture;
    muted.device.talk(true);
    auto press=muted.mic.press();
    assert(muted.device.indicator(press,true));
    muted.device.mute(true);
    muted.device.talk(false);
    assert(muted.receiver.input.retired() && !muted.turn.submissions());
    const auto first=frame(start,0,false,true);
    assert(first.at("audio")==std::string(1280,'A'));
    Fixture f;
    f.capture(capture);
    assert(f.send(start)==Result::Start && f.send(first)==Result::Frame);
    assert(f.send(first)==Result::Ignore);
    for(auto key:{"installation_id","session_id","request_id","device_id","v"}) {
        auto wrong=stop;
        wrong[key]="other";
        assert(f.send(wrong)==Result::Ignore);
    }
    for(auto key:{"pairing_generation","stream_generation"}) {
        auto stale=stop;
        stale[key]=2;
        assert(f.send(stale)==Result::Ignore);
    }
    assert(f.device.pending()==1);
    assert(f.send(stop)==Result::Stop && f.send(stop)==Result::Ignore);
    assert(f.send(frame(start,1))==Result::Ignore && f.send(start)==Result::Ignore);
    assert(!f.device.pending() && !f.sink.peak && f.turn.stops()==1);
    assert(f.turn.receive(messages.at(3)));
    assert(f.turn.submissions()==1 && f.turn.state()==RelayTurn::Phase::Complete);
    f.tick(20);
    assert(!f.sink.blocks);

    for(int test=0;test<7;++test) {
        Fixture d;
        d.capture(capture);
        assert(d.send(start)==Result::Start);
        assert(d.send(frame(start,0))==Result::Frame);
        assert(d.send(frame(start,1))==Result::Frame);
        if(test==0) {
            assert(d.send(frame(start,2))==Result::Frame);
            assert(d.send(frame(start,3))==Result::Fault);
        } else {
            d.tick(20);
            // LE -32768 impulse, then 21 output samples of group delay.
            assert(d.sink.samples[21]==-19112 && d.device.pending()==1);
            auto end=event(start,"playback.end");
            end["frame_count"]=2;
            if(test==1 || test==2) {
                assert(d.send(end)==Result::End && d.device.pending()==1);
                if(test==1) {
                    d.tick(40);
                    assert(d.sink.blocks==2 && !d.turn.stops());
                } else assert(d.send(stop)==Result::Stop);
            } else if(test==3) {
                d.device.link(false);
                d.device.link(true);
            } else {
                auto invalid=frame(start,2);
                if(test==4) invalid["sequence"]=3;
                if(test==5) invalid["audio"]="bad";
                if(test==6) { invalid=end; invalid["frame_count"]=1; }
                assert(d.send(invalid)==Result::Fault);
            }
        }
        assert(!d.sink.peak && !d.device.pending() && d.send(frame(start,2))==Result::Ignore);
    }

    auto limited=endpoint;
    limited.capture=false;
    assert(VoiceDraft(limited,Direction::Capture).retired());
    assert(!VoiceDraft(limited,Direction::Playback).retired());
    assert(VoiceDraft(limited,Direction::Playback,true).retired());
    limited.privateSink=true;
    limited.device="headphones-01";
    limited.session="session-02";
    VoiceDraft personal(limited,Direction::Playback,true);
    assert(personal.receive(start,unexpected)==Result::Ignore);
    auto routed=start;
    routed["device_id"]=limited.device;
    routed["session_id"]=limited.session;
    assert(personal.receive(routed,unexpected)==Result::Start);
    limited.playback=false;
    assert(VoiceDraft(limited,Direction::Playback,true).retired());
    VoiceDraft aborted(endpoint,Direction::Capture);
    assert(aborted.receive(capture,unexpected)==Result::Start);
    auto abort=event(capture,"capture.abort");
    abort["reason"]="revoked";
    assert(aborted.receive(abort,unexpected)==Result::Stop);
    assert(aborted.receive(frame(capture,0,true),unexpected)==Result::Ignore);
    std::puts("PASS: offline voice draft, capture, permissions, routing, PCM, drain, stop and late frames");
}
