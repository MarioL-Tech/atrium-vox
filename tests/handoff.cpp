// Hx1 disposable Relay-owned pipe exercise and a separate local status check.
// No text, IDs, PCM, credentials or runtime paths cross the fixture pipes.
#include "handoff.hpp"
#include <cstdio>

namespace {
using namespace hx;
using Word=std::string_view;

bool supported(Word role,Word fault) {
    if(role=="source") return fault=="ok" || fault=="drain" || fault=="guard" || fault=="worker";
    return role=="target" && (fault=="ok" || fault=="unavailable" || fault=="lost" ||
                              fault=="replaced" || fault=="revoked");
}

class Peer {
    static Local initial(Word fault) {
        Local status;
        status.online=fault!="unavailable";
        return status;
    }
    const Word fault;
    Local local;
    Endpoint vox;
    bool refused=false;
public:
    Peer(Word role,Word problem)
        :fault(problem),local(initial(problem)),vox(role=="source",local) {
        assert(supported(role,fault));
        if(role=="source") {
            // Fixed independently authorized prior work stresses every barrier.
            assert(vox.listen(true,true,true,true));
            vox.priorTurn(true);
        }
    }
    bool voiceOff() const { return !vox.listening() && !vox.playing(); }
    const char* command(Word line) {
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
                    assert(voiceOff());
                    return "taken";
                }
            }
        }
        // Wrong role, duplicate or out of order: consume this attempt.
        vox.stop(fault);
        refused=true;
        return "blocked";
    }
};

int pipeLoop(Peer& peer) {
    char line[6]; // longest allowed command is "retire"
    size_t n=0;
    for(;;) {
        int c=std::getchar();
        if(c==EOF) {
            peer.command("stop");
            return n || std::ferror(stdin) ? 1 : 0;
        }
        if(c=='\n') {
            auto result=peer.command(Word(line,n));
            if(std::puts(result)<0 || std::fflush(stdout)) return 1;
            n=0;
        } else {
            if(n==sizeof line || c<'a' || c>'z') {
                peer.command("stop");
                return 1;
            }
            line[n++]=char(c);
        }
    }
}

void expect(Peer& p,Word command,Word result) {
    assert(p.command(command)==result);
}
void barriers() {
    for(auto fault:{"ok","drain","guard","worker"}) {
        Peer source("source",fault);
        bool ok=Word(fault)=="ok";
        expect(source,"state","active");
        assert(!source.voiceOff());
        expect(source,"retire",ok ? "quiet" : "blocked");
        assert(source.voiceOff());
        expect(source,"state",ok ? "idle" : "blocked");
        expect(source,"stop",ok ? "idle" : "blocked");
        expect(source,"retire","blocked");
        expect(source,"take","blocked");
    }
    for(auto fault:{"unavailable","lost","replaced","revoked"}) {
        Peer target("target",fault);
        if(Word(fault)=="unavailable") expect(target,"probe","blocked");
        else {
            expect(target,"probe","ready");
            expect(target,"state","idle");
            expect(target,"take","blocked");
        }
        expect(target,"state","blocked");
        expect(target,"take","blocked");
        assert(target.voiceOff());
    }
    for(auto first:{"take","retire","bad"}) {
        Peer wrong("target","ok");
        expect(wrong,first,"blocked");
        expect(wrong,"probe","blocked");
    }
    for(auto end:{"stop","probe"}) {
        Peer target("target","ok");
        expect(target,"probe","ready");
        expect(target,end,Word(end)=="stop" ? "idle" : "blocked");
        expect(target,"take","blocked");
        expect(target,"probe","blocked");
    }
    Peer active("target","ok");
    expect(active,"probe","ready");
    expect(active,"take","taken");
    expect(active,"stop","idle");
    expect(active,"take","blocked");
    expect(active,"state","blocked");
    assert(active.voiceOff());
    Peer early("target","ok");
    expect(early,"stop","idle");
    expect(early,"probe","blocked");
    expect(early,"take","blocked");
}

void localChecks() {
    // A real partial Capture16 block must abort, not become a submission.
    Endpoint partial(true);
    assert(partial.listen(true,true,true,true) && partial.listening());
    assert(partial.retire("ok") && !partial.listening());
    Endpoint staged(true);
    assert(staged.listen(true,true,true,true));
    staged.priorTurn(false);
    assert(!staged.playing() && staged.retire("ok"));

    Local wrong;
    wrong.owner="owner-2";
    Local other;
    other.thread="other";
    Local elsewhere;
    elsewhere.endpoint="vox-2";
    Local hidden;
    hidden.visible=false;
    for(auto invalid:{wrong,other,elsewhere,hidden}) {
        Endpoint notReady(false,invalid);
        assert(!notReady.probe() && !notReady.active());
        Endpoint changed(false);
        assert(changed.probe() && !changed.take(invalid) && !changed.active());
    }
    Endpoint here(false);
    assert(here.probe() && !here.active() && !here.listen(true,true,true,true));
    assert(here.take(Local{}) && here.active() && !here.listening() && !here.playing());
    assert(!here.listen(false,true,true,true)); // no local opt-in
    assert(!here.listen(true,false,true,true)); // muted
    assert(!here.listen(true,true,false,true)); // separate listener busy
    assert(!here.listen(true,true,true,false)); // no fresh indicator
    assert(here.active() && !here.listening() && !here.playing());
    assert(here.listen(true,true,true,true) && here.listening() && !here.playing());
    std::puts("Separate local opt-in + unmute + free listener + visible indicator · Synthetic mic on · Output off");
    assert(here.stop() && !here.listen(true,true,true,true) && !here.take(Local{}));
}

// Supplied final text and selection decisions. Only Relay's separate
// runner exercises the actual routing decision, other peer and connected chat.
void show(bool de) {
    std::puts(de ? "Ich arbeite jetzt am PC." : "I’m working at my PC now.");
    Peer source("source","ok");
    expect(source,"state","active");
    assert(!source.voiceOff());
    std::puts(de ? "Verbunden · Vox · Mikrofon aus · Simulierte Ausgabe aktiv" :
                   "Connected · Vox · Mic off · Simulated output active");
    expect(source,"retire","quiet");
    expect(source,"state","idle");
    assert(source.voiceOff());
    std::puts(de ? "Vox gestoppt · Mikrofon aus · Ausgabe aus" : "Vox stopped · Mic off · Output off");
    std::puts(de ? "Simulierte Bestätigung · Verbunden mit Node" : "Simulated confirmation · Connected to Node");
    std::puts(de ? "Ich bin wieder bei Vox." : "I’m back by Vox.");
    Peer target("target","ok");
    expect(target,"probe","ready");
    expect(target,"state","idle");
    assert(target.voiceOff());
    std::puts(de ? "Vox bereit · Gespräch erlaubt · Noch nicht ausgewählt" :
                   "Vox ready · Conversation approved · Not yet selected");
    // Inject the other side's quiet confirmation here, not a local inference.
    expect(target,"take","taken");
    expect(target,"state","active");
    assert(target.voiceOff());
    std::puts(de ? "Verbunden · Vox · Mikrofon aus · Nur Text" :
                   "Connected · Vox · Mic off · Text only");
    expect(target,"take","blocked"); // no duplicate activation
    assert(target.voiceOff());

    // Independent denial examples. Node availability and the old source
    // authorization are supplied by the runner, never inferred from silence.
    Peer unchanged("source","ok");
    expect(unchanged,"state","active");
    std::puts(de ? "Node nicht verfügbar · Weiter auf Vox" : "Node unavailable · Still on Vox");
    expect(unchanged,"stop","idle");
    Peer uncertain("source","worker");
    expect(uncertain,"retire","blocked");
    assert(uncertain.voiceOff());
    std::puts(de ? "Gespräch pausiert · Gerät auswählen" : "Conversation paused · Choose where to continue");
}
}

int main(int argc,char** argv) {
    if(argc==2 && Word(argv[1])=="--check") {
        std::puts("Hx1 · supplied text and decisions · simulated peer · no speech recognition");
        show(false);
        show(true);
        barriers();
        localChecks();
        std::puts("PASS: capture abort, output veto, drain, guard, cleanup, exact target, Stop and stale events");
        return 0;
    }
    if(argc!=3 || !supported(argv[1],argv[2])) return 2;
    Peer peer(argv[1],argv[2]);
    return pipeLoop(peer);
}
