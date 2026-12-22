#include "../sim/relay_turn.hpp"
#include "../firmware/communication/mock.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

using namespace vox;
using sim::RelayTurn;
using Json=RelayTurn::Json;
using TurnPhase=RelayTurn::Phase;

static void exercise(const Json& events,bool stopFirst,bool reconnect) {
    const auto& submit=events.at(0);
    const auto& delta=events.at(1);
    const auto& get=events.at(2);
    const auto& snapshot=events.at(3);
    const auto id=submit.at("request_id").get<std::string>();
    RelayTurn turn(id,submit.at("message"));
    Meter sink;
    Vox device(turn,sink);
    assert(!turn.receive(delta) && !turn.receive(snapshot));
    device.link(true);
    device.mute(false);
    device.talk(true);
    device.talk(false);
    assert(turn.lastRequest()==submit && turn.submissions()==1);
    assert(turn.receive(delta) && !turn.receive(delta));
    assert(turn.provisional()==delta.at("text") && turn.reply().empty());

    // A separate synthetic audio source, not generated from the text delta.
    Block tone{};
    tone.fill(4321);
    const Ticket ticket=turn.playbackTicket();
    assert(ticket);
    assert(!turn.audio(device,"other",ticket,0,tone,0));
    assert(!turn.audio(device,id,ticket+1,0,tone,0));
    for(unsigned i=0;i<3;++i) assert(turn.audio(device,id,ticket,i,tone,0));
    device.tick(20);
    assert(device.state()==State::Speaking && sink.peak && device.pending()==2);
    if(stopFirst) device.interrupt();
    if(reconnect) device.link(false);
    assert(!sink.peak && !device.pending() && turn.stops()==1);
    assert(!turn.audio(device,id,ticket,3,tone,21));
    assert(!device.frame(ticket,3,tone,22));
    assert(turn.lastRequest()==submit); // no turn.cancel
    if(reconnect) {
        assert(turn.state()==TurnPhase::NeedSnapshot && turn.provisional().empty());
        assert(!turn.receive(delta) && !turn.receive(snapshot));
        device.link(true);
        assert(turn.requestSnapshot() && turn.lastRequest()==get);
        assert(!turn.requestSnapshot() && !turn.receive(delta));
    }
    assert(turn.receive(snapshot) && turn.state()==TurnPhase::Complete);
    assert(turn.reply()==snapshot.at("reply") && turn.provisional().empty());
    assert(!turn.receive(delta) && !turn.receive(snapshot));
    device.link(false);
    device.link(true);
    device.tick(100);
    assert(!turn.requestSnapshot() && !turn.audio(device,id,ticket,0,tone,101));
    assert(device.state()==State::Idle && sink.blocks==1 && !sink.peak && !device.pending());
    assert(turn.submissions()==1 && turn.stops()==1 && turn.reply()==snapshot.at("reply"));
}

static void boundaries(const Json& events) {
    for(auto blank:{" ","\r\n\t","\u00a0\u2003\u202f","\u3000\u0085","\x1c\x1f"}) {
        try { RelayTurn invalid("test",blank); assert(false); }
        catch(const std::invalid_argument&) {}
    }
    for(size_t spaces:{2047u,2048u}) {
        try {
            std::string message=std::string(spaces,' ')+"x";
            RelayTurn padded("test",message);
            padded.submitSynthetic(1);
            assert(spaces==2047 && padded.lastRequest().at("message")==message);
        } catch(const std::invalid_argument&) { assert(spaces==2048); }
    }
    {
        RelayTurn decoded("example-01","Synthetic");
        decoded.submitSynthetic(1);
        auto delta=events.at(1);
        for(auto bad:Json::array({-1,0,8193,UINT64_MAX,1.0,true,nullptr})) {
            delta["sequence"]=bad;
            assert(!decoded.receive(delta) && decoded.state()==TurnPhase::Streaming);
        }
        delta["sequence"]=1; // signed C++ int, same value as parsed JSON
        assert(decoded.receive(delta));
        delta["sequence"]=8192;
        assert(!decoded.receive(delta) && decoded.state()==TurnPhase::NeedSnapshot);
    }
    for(auto id: {std::string(),std::string(81,'a'),std::string("not/valid")}) {
        try { RelayTurn invalid(id,"hello"); assert(false); }
        catch(const std::invalid_argument&) {}
    }
    for(auto message:{std::string(),std::string(2047,'x')+"ü",std::string(1,char(255))}) {
        try { RelayTurn invalid("test",message); assert(false); }
        catch(const std::invalid_argument&) {}
    }
    RelayTurn turn("example-01",std::string(2046,'x')+"ü");
    turn.submitSynthetic(9);
    auto delta=events.at(1), snapshot=events.at(3);
    for(const auto& key:{"v","request_id","state","type"}) {
        auto wrong=snapshot;
        wrong[key]="wrong";
        assert(!turn.receive(wrong));
    }
    assert(turn.receive(delta));
    delta["sequence"]=3u;
    assert(!turn.receive(delta) && turn.provisional().empty());
    assert(!turn.playbackTicket());
    assert(turn.requestSnapshot() && turn.lastRequest()==events.at(2));
    turn.disconnected();
    assert(turn.requestSnapshot() && turn.lastRequest()==events.at(2));
    snapshot["reply"]=std::string(8191,'x')+"ü";
    assert(!turn.receive(snapshot));
    snapshot["reply"]=std::string(8190,'x')+"ü";
    assert(turn.receive(snapshot) && turn.reply().size()==8192 && turn.submissions()==1);
    assert(!turn.playbackTicket());
    auto late=snapshot;
    late.erase("reply");
    late["state"]="cancelled";
    assert(!turn.receive(late) && turn.finalSnapshot()==snapshot);
}

static void lifecycle(const Json& events) {
    auto delta=events.at(1),success=events.at(3);
    for(auto state:{"cancelled","failed","interrupted"}) {
        auto terminal=success;
        terminal["state"]=state;
        for(bool recovering:{false,true}) {
            RelayTurn turn("example-01","Synthetic");
            turn.submitSynthetic(7);
            assert(turn.receive(delta));
            if(recovering) {
                turn.disconnected();
                assert(turn.requestSnapshot());
            }
            assert(!turn.receive(terminal)); // non-success must not include reply
            auto valid=terminal;
            valid.erase("reply");
            auto wrong=valid;
            wrong["request_id"]="other";
            assert(!turn.receive(wrong));
            assert(turn.receive(valid) && turn.finalSnapshot()==valid);
            assert(turn.state()==TurnPhase::Complete && turn.reply().empty());
            assert(!turn.playbackTicket() && turn.provisional().empty());
            turn.disconnected();
            assert(!turn.receive(success) && !turn.receive(delta) && !turn.requestSnapshot());
            assert(turn.finalSnapshot()==valid && turn.submissions()==1);
        }
    }
    for(auto phase:{TurnPhase::Ready,TurnPhase::Streaming,TurnPhase::NeedSnapshot,
                    TurnPhase::Waiting,TurnPhase::Complete}) {
        RelayTurn turn("example-01","Synthetic");
        if(phase!=TurnPhase::Ready) {
            turn.submitSynthetic(8);
            assert(turn.receive(delta));
            if(phase==TurnPhase::Complete) assert(turn.receive(success));
            if(phase==TurnPhase::Waiting || phase==TurnPhase::NeedSnapshot) turn.disconnected();
            if(phase==TurnPhase::Waiting) assert(turn.requestSnapshot());
        }
        assert(turn.state()==phase);
        auto count=turn.submissions();
        turn.revoke();
        turn.disconnected();
        turn.revoke();
        assert(!turn.receive(delta) && !turn.receive(success) && !turn.requestSnapshot());
        try { turn.submitSynthetic(9); assert(false); } catch(const std::logic_error&) {}
        assert(turn.state()==TurnPhase::Revoked && turn.reply().empty() && turn.provisional().empty());
        assert(turn.lastRequest().is_null() && turn.finalSnapshot().is_null());
        assert(!turn.playbackTicket() && turn.submissions()==count);
    }
    RelayTurn turn("example-01","Synthetic");
    Meter sink;
    Vox device(turn,sink);
    device.link(true);
    device.mute(false);
    device.talk(true);
    device.talk(false);
    auto ticket=turn.playbackTicket();
    Block tone{};
    tone.fill(4321);
    assert(turn.audio(device,"example-01",ticket,0,tone,0));
    assert(turn.audio(device,"example-01",ticket,1,tone,0));
    device.tick(20);
    assert(sink.peak && device.pending());
    device.interrupt(); // local owner stops output independently of the text reader
    turn.revoke();
    device.link(false);
    device.link(true);
    assert(!turn.audio(device,"example-01",ticket,2,tone,40) && !turn.receive(success));
    device.tick(40);
    assert(!sink.peak && !device.pending() && sink.blocks==1 && turn.stops()==1);
    std::puts("PASS: terminal precedence, irreversible reader revocation and local queue stop");
}

// Optional external test data only. No raw frame parser or protocol dependency.
static void readers(const Json& cases) {
    unsigned observations=0;
    for(const auto& trace:cases) {
        RelayTurn turn(trace.at("request_id"),"Synthetic");
        turn.submitSynthetic(1);
        Json actual=Json::array();
        for(const auto& step:trace.at("steps")) {
            const auto& op=step.at("op");
            if(op=="receive") turn.receive(step.at("event"));
            else if(op=="disconnect") turn.disconnected();
            else if(op=="revoke") turn.revoke();
            else if(op=="observe") {
                turn.requestSnapshot();
                Json recovery=turn.state()==TurnPhase::Waiting ? turn.lastRequest() : Json(nullptr);
                actual.push_back({{"preview",turn.provisional()},{"final",turn.finalSnapshot()},
                                  {"recovery",recovery}});
                ++observations;
            } else throw std::invalid_argument("Unknown reader fixture operation");
        }
        assert(actual==trace.at("expected") && turn.submissions()==1);
    }
    assert(!cases.empty() && observations);
    std::printf("PASS: %zu decoded reader traces, %u observations\n",cases.size(),observations);
}

int main(int argc,char** argv) {
    std::ifstream input("tests/relay-draft1.json");
    Json events=Json::parse(input);
    exercise(events,true,false);
    exercise(events,true,true);
    exercise(events,false,true);
    boundaries(events);
    lifecycle(events);
    if(argc==2) {
        std::ifstream suite(argv[1]);
        readers(Json::parse(suite).at("readers"));
    } else if(argc!=1) return 2;
    std::puts("PASS: atrium.draft1 synthetic text, interruption, recovery, no replay or resubmit");
}
