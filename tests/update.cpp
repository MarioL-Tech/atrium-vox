#include "../firmware/esp32c3/main/update.hpp"
#include <cassert>
#include <fstream>
#include <vector>

using namespace vox::update;
using Bytes=std::vector<Byte>;
Bytes load(const char* path) {
    std::ifstream input(path,std::ios::binary);
    assert(input);
    return Bytes(std::istreambuf_iterator<char>(input),{});
}

struct Flash {
    bool begun=false,aborted=false,finished=false,selected=false;
    int fail=0;
    Bytes image;
    bool begin(size_t n) {
        assert(!begun && n<=slot);
        begun=true;
        return fail!=1;
    }
    bool write(const Byte* block,size_t n) {
        assert(begun && !finished && !aborted && n<=2048);
        image.insert(image.end(),block,block+n);
        return fail!=2;
    }
    void abort(){ assert(begun && !finished); aborted=true; }
    bool finish(){ assert(begun && !aborted); finished=true; return fail!=3; }
    bool select(){ assert(finished && !aborted); selected=fail!=4; return selected; }
};

namespace {
constexpr int64_t firstUs=1000999, intervalUs=15000000, dueUs=firstUs+intervalUs;

struct Trial {
    Health health;
    Health::Link link{true,false};
    bool serving=true;
    int marks=0;
    enum Edge { None, DuringStart, DuringSample, ServerGone, Offline, AfterAdmission };

    void reconnect() {
        link={false,true}; // station disconnect or stop
        link.online=true;  // GOT_IP does not clear the interruption
    }
    bool check(int64_t now,Edge edge=None) {
        auto observe=[&](bool consume){
            // Offline between the callback's clear and latch operations.
            if (!consume && edge==Offline) link.online=false;
            auto snapshot=link;
            if (consume) link.interrupted=false;
            return snapshot;
        };
        auto clock=[&]{
            if (edge==DuringSample) reconnect();
            if (edge==ServerGone) serving=false;
            return now;
        };
        if (edge==DuringStart) {
            reconnect(); // after the loop's online copy, before start returns
            serving=true;
        }
        if (!health.ready(observe,[&]{return serving;},clock)) return false;
        if (edge==AfterAdmission) link={false,true};
        ++marks;
        return true;
    }
    void finishFrom(int64_t anchor) {
        assert(!check(anchor+intervalUs-1) && marks==0);
        assert(check(anchor+intervalUs) && marks==1);
    }
};

void checkTrial(){
    Trial normal,zero;
    assert(!normal.check(firstUs) && !normal.check(dueUs-999));
    normal.finishFrom(firstUs);
    assert(!zero.check(0));
    zero.finishFrom(0);

    Trial starting;
    starting.serving=false;
    assert(!starting.check(firstUs));
    assert(!starting.check(dueUs,Trial::DuringStart));
    starting.finishFrom(dueUs);

    Trial missing;
    assert(!missing.check(firstUs));
    missing.serving=false;
    assert(!missing.check(dueUs));
    missing.serving=true;
    assert(!missing.check(dueUs+1));
    missing.finishFrom(dueUs+1);

    Trial stale;
    assert(!stale.check(firstUs));
    stale.link={false,true}; // disconnect after the loop's connected copy
    assert(!stale.check(dueUs));
    stale.link.online=true;
    assert(!stale.check(dueUs+1));
    stale.finishFrom(dueUs+1);

    Trial restored;
    assert(!restored.check(firstUs));
    restored.reconnect();
    restored.reconnect();
    assert(!restored.check(dueUs));
    restored.finishFrom(dueUs);

    for (auto edge:{Trial::DuringSample,Trial::ServerGone,Trial::Offline}) {
        Trial failed;
        assert(!failed.check(firstUs) && !failed.check(dueUs,edge));
        failed.serving=true;
        failed.link.online=true;
        assert(!failed.check(dueUs+1));
        failed.finishFrom(dueUs+1);
    }
    for (int64_t invalid:{int64_t(-1),firstUs+1}) {
        Trial clock;
        assert(!clock.check(firstUs) && !clock.check(firstUs+2));
        assert(!clock.check(invalid) && !clock.check(dueUs));
        clock.finishFrom(dueUs);
    }
    Trial late;
    assert(!late.check(firstUs) && late.check(dueUs,Trial::AfterAdmission));
    assert(!late.link.online && late.marks==1); // no recall after the final snapshot
    std::puts("PASS: observed trial continuity, server start, clock, final admission and late loss");
}
}

int main(int argc,char** argv){
    assert(argc==4);
    auto package=load(argv[1]),key=load(argv[2]),other=load(argv[3]);
    auto exercise=[&](const Bytes& data,const Bytes& pub,uint32_t current,Flash& flash,size_t length){
        size_t used=0;
        auto read=[&](Byte* out,size_t count){
            if (used+count>data.size()) return false;
            std::memcpy(out,data.data()+used,count);
            used+=count;
            return true;
        };
        return install(length,current,pub.data(),pub.size(),read,flash);
    };
    const size_t size=package.size();
    Flash good;
    assert(exercise(package,key,1,good,size)==Result::Staged && good.selected);
    assert(good.image==Bytes(package.begin()+headerSize,package.end()));
    Flash f;
    assert(exercise(package,other,1,f,size)==Result::Rejected);
    assert(exercise(package,key,2,f,size)==Result::Rejected);
    assert(exercise(package,key,3,f,size)==Result::Rejected);
    assert(exercise(package,key,1,f,size-1)==Result::Rejected);
    assert(exercise(package,key,1,f,slot+headerSize+1)==Result::Rejected);
    for (auto index:{0,8,12,16,48,53,127,128,140,160,176,208}) {
        auto wrong=package;
        wrong[index]^=1;
        assert(exercise(wrong,key,1,f,size)==Result::Rejected);
    }
    assert(!f.begun);
    for (int fail=1;fail<=4;++fail) {
        Flash broken;
        broken.fail=fail;
        assert(exercise(package,key,1,broken,size)==Result::Storage && !broken.selected);
        assert(broken.aborted==(fail==2));
    }
    auto corrupt=package;
    corrupt.back()^=1;
    assert(exercise(corrupt,key,1,f,size)==Result::Rejected && f.aborted && !f.selected);
    Flash interrupted;
    corrupt.pop_back();
    assert(exercise(corrupt,key,1,interrupted,size)==Result::Interrupted && interrupted.aborted);
    checkTrial();
    std::puts("PASS: verified upload, wrong signer/target/version, corruption, interruption, storage errors, health gate");
}
