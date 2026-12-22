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
    Health h;
    assert(!h.ready(100,true,true) && !h.ready(15099,true,true));
    assert(!h.ready(15100,false,true) && !h.ready(32000,true,false));
    assert(!h.ready(33000,true,true) && h.ready(48000,true,true));
    std::puts("PASS: verified upload, wrong signer/target/version, corruption, interruption, storage errors, health gate");
}
