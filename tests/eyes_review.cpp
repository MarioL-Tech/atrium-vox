// No IDF, network or owner input. The positive path exists only in this fake.
#include "../firmware/esp32c3/main/eyes_review.hpp"
#include <cassert>
#include <cstdio>
#include <future>
#include <thread>
#include <vector>

namespace {
using namespace vox::eyes;
constexpr int64_t start=1000000;
struct Board {
    Snapshot live{{0x10000,0x10000,{7,6}},{}};
    IdleOnce action;
    int64_t now=start;
    uint8_t boot=1;
    unsigned reads=0,offers=0,takes=0,changeAt=0;
    bool valid=true,readable=true,trial=false,staged=false,loss=false;
    bool approved=false,slow=false;
    Board() {
        for (unsigned i=0;i<2;++i) {
            live.images[i].length=900000+i;
            live.images[i].digest.fill(10+i);
        }
    }
    bool stable() const { return !trial && !staged && !loss; }
    int64_t nowUs() const { return now; }
    bool layout(Layout& out) {
        out=live.layout;
        if (++reads==changeAt) out.sequence[0]+=2;
        return valid;
    }
    bool image(unsigned i,Image& out) {
        if (slow) now+=1000000;
        out=live.images[i];
        return readable;
    }
    bool nonce(std::array<uint8_t,16>& out) const { out.fill(boot);return true; }
    void offer(const Review& review,bool (*)()) {
        ++offers;
        action={review,now};
    }
    bool consume(IdleOnce& out) {
        ++takes;
        out=action;
        return approved;
    }
};

struct Bus {
    Board& b;
    explicit Bus(Board& board):b(board){}
    bool selected=false,payload=false,badClose=false,failPixel=false;
    unsigned opens=0,closes=0,writes=0,bytes=0;
    int64_t beforeOn=0,beforeHold=0,beforeSleep=0;
    std::vector<std::vector<uint8_t>> commands;
    std::vector<unsigned> delays;
    std::promise<void>* entered=nullptr;
    std::future<void>* release=nullptr;
    bool open() { ++opens;return true; }
    bool reset(bool) { return true; }
    void delayMs(unsigned ms) {
        assert(!selected);
        delays.push_back(ms);
        b.now+=1000*ms;
    }
    bool select(bool active) {
        assert(active!=selected);
        selected=active;
        if (!active && commands.size()==139 && beforeHold) b.now=start+beforeHold;
        return true;
    }
    bool data(bool active) {
        assert(selected);
        payload=active;
        if (!active && commands.size()==48 && beforeOn) b.now=start+beforeOn;
        if (!active && commands.size()==140 && beforeSleep) b.now=start+beforeSleep;
        return true;
    }
    bool write(const uint8_t* src,size_t size) {
        assert(selected && size>0 && size<=64);
        ++writes;
        if (!payload) commands.emplace_back();
        if (payload && failPixel && commands.back()[0]==0x2c) return false;
        commands.back().insert(commands.back().end(),src,src+size);
        bytes+=size;
        b.now+=2*size;
        return true;
    }
    bool close() {
        assert(!selected);
        ++closes;
        if (entered) {
            entered->set_value();
            release->wait();
        }
        return !badClose;
    }
};

struct Fixture {
    Board board;
    Bus bus{board};
    Candidate<Bus,Board> gate{bus,board};
    void prepare() {
        gate.prepare(nullptr);
        assert(!bus.opens && !bus.writes);
        board.approved=true;
    }
    void deny() {
        assert(!gate.activate() && !gate.activate() && !bus.opens);
        assert(gate.beginUpdate() && !gate.beginUpdate());
    }
};

void refusals(){
    // The linked owner seam neither invokes a callback nor returns a proof.
    offer(Review{},[]()->bool{assert(false);return true;});
    IdleOnce empty;
    assert(!consumeOwnerAction(empty));
    for (int fault=0;fault<8;++fault) {
        Fixture f;
        auto& b=f.board;
        switch(fault) {
        case 0:b.trial=true;break;
        case 1:b.staged=true;break;
        case 2:b.valid=false;break;
        case 3:b.live.layout.selected=0x200000;break;
        case 4:b.live.layout.sequence={5,6};break;
        case 5:b.changeAt=2;break;
        case 6:b.boot=0;break;
        case 7:b.readable=false;break;
        }
        f.prepare();
        assert(!b.offers);
        f.deny();
    }
    for (int fault=0;fault<16;++fault) {
        Fixture f;
        f.prepare();
        auto& b=f.board;
        assert(b.offers==1);
        switch(fault) {
        case 0:b.approved=false;break;
        case 1:b.action.reviewed.boot[2]++;break;
        case 2:b.action.reviewed.snapshot.images[0].digest[0]++;break;
        case 3:b.action.issuedUs--;break;
        case 4:b.action.issuedUs++;break;
        case 5:b.now+=2000000;break;
        case 6:b.slow=true;break;
        case 7:b.live.images[0].length++;break;
        case 8:b.live.images[1].digest[31]++;break;
        case 9:b.live.layout.sequence={9,6};break;
        case 10:b.changeAt=4;break;
        case 11:b.valid=false;break;
        case 12:b.trial=true;break;
        case 13:b.staged=true;break;
        case 14:b.loss=true;break;
        case 15:b.now--;break;
        }
        f.deny();
        assert(b.takes==1);
    }
    Fixture prior,next;
    prior.prepare();
    next.board.boot=2;
    next.prepare();
    next.board.action=prior.board.action;
    next.deny();
    std::puts("PASS: inert owner, boot, trial, state, remeasurement, stale intent and replay refusals");
}

void timing(){
    for (int fault=0;fault<7;++fault) {
        Fixture f;
        f.prepare();
        auto& b=f.bus;
        // Last D/C handoff before On, last seed release, last D/C before Sleep.
        if (fault==0) b.beforeOn=5000000-(2+150000+231060+2000000+150004);
        if (fault==1) b.beforeHold=2900000;
        if (fault==2) b.beforeHold=5000000-2150004;
        if (fault==3) b.beforeSleep=5000000-150002;
        if (fault==4) b.failPixel=true;
        if (fault==5) b.badClose=true;
        if (fault==6) b.beforeOn=5000000-(2+150000+231060+2000000+150004)-1;
        const bool ok=fault==6;
        assert(f.gate.activate()==ok && !f.gate.activate());
        assert(b.opens==1 && b.closes==1 && !b.selected);
        assert(f.gate.beginUpdate()==ok);
        if (!fault) assert(b.commands.size()==48 && b.commands.back()[0]==0x11);
        if (fault==1 || fault==2) assert(b.commands.size()==139 && b.delays.size()==5);
        if (fault==3) assert(b.commands.size()==140 && b.commands.back()[0]==0x28);
        if (fault==4) assert(b.commands.size()==52 && b.commands.back().size()==1);
        if (ok) assert(f.board.now==start+4999999 && b.delays[5]==2000);
    }
    std::puts("PASS: reserve through On, hold and sleep; failed transfer or cleanup seals the boot");
}

void exclusion(){
    Fixture cold;
    assert(cold.gate.beginUpdate());
    cold.prepare();
    assert(!cold.board.offers && !cold.gate.activate());
    Fixture update;
    update.prepare();
    assert(update.gate.beginUpdate());
    assert(!update.gate.activate() && !update.gate.beginUpdate());
    assert(!update.bus.opens && !update.board.takes);

    Fixture f;
    f.prepare();
    std::promise<void> entered,release;
    auto wait=release.get_future();
    f.bus.entered=&entered;
    f.bus.release=&wait;
    std::thread display([&]{assert(f.gate.activate());});
    entered.get_future().wait();
    assert(!f.gate.beginUpdate() && !f.gate.activate());
    release.set_value();
    display.join();
    assert(f.gate.beginUpdate() && !f.gate.activate() && !f.gate.beginUpdate());

    Board plain;
    Bus expected(plain);
    vox::GC9A01<Bus,true,vox::ReferenceFrame::IdleFace> reference(expected);
    assert(reference.showOnce());
    assert(f.bus.commands==expected.commands && f.bus.delays==expected.delays);
    assert(f.bus.writes==2043 && f.bus.bytes==115706 && f.bus.closes==1);
    assert(f.board.takes==1 && f.board.reads==4);
    std::puts("PASS: static Idle(0) identical to pinned wire trace, 2043 writes; exclusive through close");
}
}

int main(){
    refusals();
    timing();
    exclusion();
}
