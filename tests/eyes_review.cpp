// No IDF, network or owner input. The positive path exists only in this fake.
#include "../firmware/esp32c3/main/eyes_review.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <future>
#include <optional>
#include <thread>
#include <type_traits>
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
    bool ticks=false;
    int64_t beforeOn=0,beforeHold=0,beforeOff=0,beforeSleep=0,closeAt=0;
    std::vector<std::vector<uint8_t>> commands;
    std::vector<unsigned> delays;
    std::promise<void>* entered=nullptr;
    std::future<void>* release=nullptr;
    bool open() { ++opens;return true; }
    bool reset(bool) { return true; }
    void delayMs(unsigned ms) {
        assert(!selected);
        delays.push_back(ms);
        // Same absolute tick grid for every wait, including wire time.
        if (ticks) b.now=(b.now/10000+ms/10+1)*10000;
        else b.now+=1000*ms;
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
        if (!active && commands.size()==139 && beforeOff) b.now=start+beforeOff;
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
        if (closeAt) b.now=start+closeAt;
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

// Hypothetical owner decision only. No Candidate, bus, installation or
// pre-erase authorization. Assume trusted measurements and authenticated
// identities; numbers below are fictional labels, not credentials.
namespace owner {
constexpr unsigned slotA=0x10000,slotB=0x200000;
struct Evidence {
    unsigned board,peer;
    Review review;
    bool bothValid,stable;
    bool matches(unsigned winner,const Image& a,const Image& b) const {
        const auto& s=review.snapshot;
        return board==11 && peer==12 && bothValid && stable && review.readyUs>=0 &&
               review.boot!=decltype(review.boot){} && s.layout.valid() &&
               s.layout.running==winner && s.images[0]==a && s.images[1]==b;
    }
};

// The external audit fixes roles independently of either observation.
const Image recovery{800001,{1}},oldDisplay{800002,{2}},eyesOff{800003,{3}};
const Evidence before{11,12,{{1},{{slotA,slotA,{7,6}},{recovery,oldDisplay}},9000000},true,true};
const Evidence after{11,12,{{2},{{slotB,slotB,{7,8}},{recovery,eyesOff}},1000000},true,true};
bool ordered(const Evidence& prior,const Evidence& current) {
    return prior.matches(slotA,recovery,oldDisplay) && current.matches(slotB,recovery,eyesOff) &&
           prior.review.boot!=current.review.boot &&
           prior.review.snapshot.layout.sequence[0]==current.review.snapshot.layout.sequence[0];
}

struct Ticket {
    Review review;
    unsigned board,peer,channel,owner,gesture,challenge;
    bool staticIdleOnce;
    int64_t issuedUs;
    bool operator==(const Ticket& t) const {
        return review==t.review && board==t.board && peer==t.peer && channel==t.channel &&
               owner==t.owner && gesture==t.gesture && challenge==t.challenge &&
               staticIdleOnce==t.staticIdleOnce && issuedUs==t.issuedUs;
    }
};

// The caller is assumed to provide one attempt per boot. Only this object
// is single-use, even on denial. A local refusal cannot rule out an earlier
// release. The helper uses suspend-inclusive event time; the device has its
// own unrelated origin.
class Attempt {
    enum Step { ReviewShown,Clicked,Issued,Released,Spent };
    Step step;
    Ticket bound;
    int64_t clickUs=-1;
    static bool fresh(int64_t from,int64_t to) {
        return from>=0 && to>=from && to-from<2000000;
    }
    bool advance(Step expected,Step next,bool ok) {
        step=(step==expected && ok) ? next : Spent;
        return step!=Spent;
    }
public:
    Attempt(const Evidence& prior,const Evidence& current):
        step(ordered(prior,current)?ReviewShown:Spent),
        bound{current.review,current.board,current.peer,13,14,0,0,true,-1} {}
    Attempt(const Attempt&)=delete;
    Attempt& operator=(const Attempt&)=delete;
    // A protected gesture mints a fresh correlation, never a paired session.
    bool click(unsigned presentOwner,unsigned gesture,int64_t eventUs) {
        if (!advance(ReviewShown,Clicked,presentOwner==bound.owner && gesture && eventUs>=0))
            return false;
        clickUs=eventUs;
        bound.gesture=gesture;
        return true;
    }
    bool issue(unsigned gesture,unsigned nonce,int64_t deviceUs,Ticket& out) {
        if (!advance(Clicked,Issued,gesture==bound.gesture && nonce && deviceUs>=bound.review.readyUs))
            return false;
        bound.challenge=nonce;
        bound.issuedUs=deviceUs;
        out=bound;
        return true;
    }
    bool release(const Ticket& echo,int64_t received,int64_t lastRelease) {
        return advance(Issued,Released,echo==bound && fresh(clickUs,received) &&
                       lastRelease>=received && fresh(clickUs,lastRelease));
    }
    bool take(const Ticket& proof) {
        const bool released=step==Released;
        step=Spent;
        return released && proof==bound;
    }
    bool wouldAdmit(const Ticket& proof,const Evidence& live,int64_t returned,int64_t handoff) {
        return take(proof) && live.matches(slotB,recovery,eyesOff) &&
               live.review==bound.review && fresh(bound.issuedUs,returned) &&
               handoff>=returned && fresh(bound.issuedUs,handoff);
    }
};

static_assert(!std::is_copy_assignable_v<Attempt> && !std::is_move_assignable_v<Attempt>);

void check() {
    // Independent clocks. With no pause, device issue is 120 s after ready.
    constexpr int64_t click=730000000,issue=121000000;
    auto deny=[](const Evidence& prior,const Evidence& now) {
        Attempt rejected(prior,now);
        assert(!rejected.click(14,15,click));
    };
    auto x=before,y=after;
    x.review.snapshot.images[1]=eyesOff;deny(x,after); // prospective B is not old B
    y.review.snapshot.images[1]=oldDisplay;deny(before,y);
    y=after;y.review.snapshot.images={eyesOff,recovery};deny(before,y);
    y=after;y.review.snapshot.layout={slotA,slotA,{7,6}};deny(before,y);
    x=before;x.review.snapshot.layout={slotB,slotB,{7,8}};deny(x,after);
    x=before;x.review.snapshot.layout={slotA,slotA,{9,6}};deny(x,after);
    y=after;y.review.boot=before.review.boot;deny(before,y);
    y=after;y.bothValid=false;deny(before,y);
    y=after;++y.peer;deny(before,y);

    Ticket early{};
    Attempt paired(before,after),premature(before,after),previous(before,after),later(before,after);
    assert(!paired.click(0,15,click) && !paired.click(14,15,click));
    assert(!premature.issue(15,16,issue,early) && !premature.click(14,15,click));
    assert(previous.click(14,17,click-1) && previous.issue(17,16,issue,early));
    Ticket current{};
    assert(later.click(14,15,click) && later.issue(15,16,issue,current));
    assert(!later.release(early,click+1,click+2) && !later.release(current,click+1,click+2));
    assert(!previous.issue(17,18,issue+1,current) && !previous.release(early,click+1,click+2));

    enum Result { NoRelease,Denied,Admitted };
    auto journey=[](int64_t pause,int64_t returned,int64_t handoff,Result want) {
        Attempt once(before,after);
        Ticket t{};
        // Pause AFTER click, BEFORE issue. Then 30 ms outbound and 20 ms
        // helper work. Returned and handoff are offsets from device issue.
        assert(once.click(14,15,click) && once.issue(15,16,issue+pause,t));
        const auto arrival=click+pause+30000;
        const bool sent=once.release(t,arrival,arrival+20000);
        assert(sent==(want!=NoRelease));
        const auto origin=issue+pause;
        assert(t.issuedUs==origin);
        assert(once.wouldAdmit(t,after,origin+returned,origin+handoff)==(want==Admitted));
        assert(!once.wouldAdmit(t,after,origin+returned,origin+handoff));
        assert(!once.release(t,arrival,arrival+20000));
        assert(!once.click(14,18,click+pause+handoff));
    };
    journey(0,150000,1800000,Admitted);
    journey(120000000,150000,1800000,NoRelease); // modeled helper suspend
    journey(1949999,150000,1800000,Admitted);
    journey(1950000,150000,1800000,NoRelease);
    // 1.55 s helper and 1.8 s device pass; 3.3 s total is not a third gate.
    journey(1500000,150000,1800000,Admitted);
    journey(1500000,2000000,2010000,Denied);
    journey(1500000,150000,1999999,Admitted);
    journey(1500000,150000,2000000,Denied);

    auto changed=[](auto alter) {
        Attempt once(before,after);
        Ticket t{};
        assert(once.click(14,15,click) && once.issue(15,16,issue,t));
        assert(once.release(t,click+1,click+2));
        auto live=after;
        auto proof=t;
        alter(proof,live);
        assert(!once.wouldAdmit(proof,live,issue+3,issue+4));
        assert(!once.wouldAdmit(t,after,issue+3,issue+4));
    };
    changed([](Ticket& t,Evidence&){++t.owner;});
    changed([](Ticket& t,Evidence&){++t.channel;});
    changed([](Ticket& t,Evidence&){++t.challenge;});
    changed([](Ticket& t,Evidence&){++t.issuedUs;});
    changed([](Ticket& t,Evidence&){t.staticIdleOnce=false;});
    changed([](Ticket&,Evidence& e){++e.board;});
    changed([](Ticket&,Evidence& e){e.stable=false;});
    changed([](Ticket&,Evidence& e){++e.review.boot[15];});
    changed([](Ticket&,Evidence& e){e.review.snapshot.layout.sequence[1]+=2;});
    for (unsigned i:{0,1}) {
        changed([i](Ticket& t,Evidence&){++t.review.snapshot.images[i].length;});
        changed([i](Ticket&,Evidence& e){++e.review.snapshot.images[i].digest[31];});
    }
    std::puts("PASS: hypothetical owner only; ordered roles, one gesture, independent strict deadlines");
}
}

// Separate integration test. Only the fake below hands a modeled proof
// to Candidate. Its own remeasurement and open guard decide the outcome;
// the helper does not consult wouldAdmit or predict the final clock.
struct ProofBoard : Board {
    std::optional<owner::Attempt> attempt;
    owner::Ticket proof{};
    unsigned images[2]{},samples=0;
    int64_t gapUs=0,checkedAt=-1,guardedAt=-1;

    ProofBoard() {
        live=owner::after.review.snapshot;
        boot=2;
    }
    void offer(const Review& review,bool (*)()) {
        ++offers;
        assert(!attempt && review.snapshot==live && review.readyUs==now);
        attempt.emplace(owner::before,owner::Evidence{11,12,review,valid,stable()});
    }
    bool consume(IdleOnce& out) {
        ++takes;
        if (!attempt || !attempt->take(proof)) return false;
        out={proof.review,proof.issuedUs};
        return true;
    }
    bool image(unsigned i,Image& out) {
        assert(i<2);
        if (++images[i]==2) now+=820000;
        return Board::image(i,out);
    }
    int64_t nowUs() {
        if (images[1]!=2) return now;
        // Script the first two clock observations after remeasurement:
        // the post-measure check, then an extra scheduling gap at open.
        if (++samples==1) return checkedAt=now;
        if (samples==2) guardedAt=now+gapUs;
        return now+gapUs;
    }
};

void handoff() {
    enum Case { Healthy,LastUs,Tie,Late,ChangedA,WrongGesture,HelperExpired };
    for (auto test:{Healthy,LastUs,Tie,Late,ChangedA,WrongGesture,HelperExpired}) {
        ProofBoard b;
        Bus bus(b);
        Candidate<Bus,ProofBoard> gate(bus,b);
        gate.prepare(nullptr);
        assert(b.offers==1 && !b.approved && !bus.opens && b.reads==2);
        assert(b.images[0]==1 && b.images[1]==1 && b.attempt);
        auto& attempt=*b.attempt;

        constexpr int64_t click=730000000;
        const int64_t pause=test==HelperExpired ? 1950000 : 1500000;
        const auto issue=b.now+120000000+pause;
        b.now=issue;
        assert(attempt.click(14,15,click) && attempt.issue(15,16,b.now,b.proof));
        const auto arrival=click+pause+30000;
        const bool sent=attempt.release(b.proof,arrival,arrival+20000);
        if (test==HelperExpired) {
            assert(!sent && !attempt.release(b.proof,arrival,arrival+20000));
            assert(!b.takes && !bus.opens && !bus.writes);
            continue; // no proof, no dispatch
        }
        assert(sent && b.proof.issuedUs==issue);
        if (test==ChangedA) ++b.live.images[0].digest[31];
        if (test==WrongGesture) ++b.proof.gesture;
        b.now=issue+150000;
        // 150 ms return + two 820 ms reads = 1790 ms, still timely in
        // every boundary case. Only the final open observation varies.
        const int64_t edge=test==LastUs ? 1999999 : test==Tie ? 2000000 :
                           test==Late ? 2000001 : 1800000;
        b.gapUs=edge-1790000;
        const bool success=test==Healthy || test==LastUs;
        const bool ok=gate.activate();
        assert(ok==success);
        // Even a corrected retry cannot reuse the gesture or this boot.
        if (test==WrongGesture) --b.proof.gesture;
        if (test==ChangedA) b.live=b.proof.review.snapshot;
        assert(!gate.activate() && b.takes==1 && !attempt.take(b.proof));
        const unsigned passes=test==WrongGesture ? 1 : 2;
        assert(b.images[0]==passes && b.images[1]==passes && b.reads==2*passes);
        if (test==ChangedA || test==WrongGesture) {
            assert(!b.samples && b.guardedAt==-1);
        } else {
            assert(b.checkedAt==issue+1790000 && b.guardedAt==issue+edge);
        }
        assert(bus.opens==unsigned(success) && bus.closes==unsigned(success));
        assert(bus.writes==(success ? 2043u : 0u));
        // A veto inside renderer open seals, unlike a pre-render refusal.
        assert(gate.beginUpdate()==(test!=Tie && test!=Late));
    }
    std::puts("PASS: synthetic Candidate handoff, split clocks, both slot reads and strict open guard");
}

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
    // At 100 Hz, On must still cover three waits, hold two and the
    // terminal commands one. Equality is too late at every handoff.
    constexpr int64_t on=5000000-(2+160000+231060+2010000+160004);
    constexpr int64_t hold=5000000-(2010000+160004);
    constexpr int64_t off=5000000-160004,sleep=5000000-160002;
    for (bool ticks:{false,true}) {
        // Former failure: at the same On handoff the exact model finished
        // but the rounded hold woke at +4850000, too late even for Off.
        Fixture late;
        late.prepare();
        late.bus.ticks=ticks;
        late.bus.beforeOn=2455000;
        assert(!late.gate.activate() && late.bus.commands.back()[0]==0x11);
        assert(late.bus.closes==1 && !late.gate.beginUpdate() && !late.gate.activate());

        // Recreate that hold handoff independently of the earlier On veto.
        Fixture frame;
        frame.prepare();
        frame.bus.ticks=ticks;
        frame.bus.beforeHold=2841060;
        assert(!frame.gate.activate() && frame.bus.delays.size()==5);
        assert(frame.bus.commands.back()[0]==0x2c && frame.bus.closes==1);
        assert(!frame.gate.beginUpdate() && !frame.gate.activate());
    }
    for (int early:{0,1}) {
        for (auto edge:{&Bus::beforeOn,&Bus::beforeHold,&Bus::beforeOff,&Bus::beforeSleep,&Bus::closeAt}) {
            Fixture f;
            f.prepare();
            auto& b=f.bus;
            const auto limit=edge==&Bus::beforeOn ? on : edge==&Bus::beforeHold ? hold :
                edge==&Bus::beforeOff ? off : edge==&Bus::beforeSleep ? sleep : 5000000;
            b.*edge=limit-early;
            assert(f.gate.activate()==bool(early) && !f.gate.activate());
            assert(b.opens==1 && b.closes==1 && !b.selected);
            assert(f.gate.beginUpdate()==bool(early) && !f.gate.beginUpdate());
            if (early || edge==&Bus::closeAt) {
                assert(b.commands.size()==141 && b.commands.back()[0]==0x10 && b.delays[5]==2000);
            } else if (edge==&Bus::beforeOn) {
                assert(b.commands.size()==48 && b.commands.back()[0]==0x11);
            } else if (edge==&Bus::beforeSleep) {
                assert(b.commands.size()==140 && b.commands.back()[0]==0x28);
            } else {
                assert(b.commands.size()==139 && b.delays.size()==(edge==&Bus::beforeHold ? 5 : 6));
            }
        }
    }
    for (bool transfer:{false,true}) {
        Fixture f;
        f.prepare();
        auto& b=f.bus;
        b.failPixel=transfer;
        b.badClose=!transfer;
        assert(!f.gate.activate() && !f.gate.activate());
        assert(b.opens==1 && b.closes==1 && !b.selected);
        assert(!f.gate.beginUpdate());
        if (transfer) assert(b.commands.size()==52 && b.commands.back().size()==1);
    }
    std::puts("PASS: exact and 100 Hz vetoes; strict On/hold/off/sleep/close edges and failure sealing");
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
    assert(f.board.now==start+2871412);
    Fixture rounded;
    rounded.prepare();
    rounded.bus.ticks=true;
    assert(rounded.gate.activate() && !rounded.gate.activate());
    assert(rounded.board.now==start+2940000 && rounded.bus.closes==1);
    assert(rounded.bus.commands==expected.commands && rounded.bus.delays==expected.delays);
    assert(rounded.bus.writes==2043 && rounded.bus.bytes==115706);
    assert(rounded.gate.beginUpdate() && !rounded.gate.beginUpdate());
    assert(f.board.takes==1 && f.board.reads==4);
    std::puts("PASS: static Idle(0) identical to pinned wire trace, 2043 writes; exclusive through close");
}

// Host-only input to idle_frame.py. Each line is one recorded command
// including its payload, assembled from the candidate's actual bus writes.
int idleStream() {
    Fixture f;
    f.prepare();
    if (!f.gate.activate() || f.bus.opens!=1 || f.bus.closes!=1 ||
        f.bus.writes!=2043 || f.bus.bytes!=115706) return 1;
    for (const auto& command:f.bus.commands) {
        for (auto byte:command) std::printf("%02x",unsigned(byte));
        std::putchar('\n');
    }
    return std::fflush(stdout) || std::ferror(stdout);
}
}

int main(int argc,char** argv){
    if (argc==2 && !std::strcmp(argv[1],"--idle-stream")) return idleStream();
    if (argc!=1) return 2;
    owner::check();
    handoff();
    refusals();
    timing();
    exclusion();
}
