#include "../sim/setup_demo.hpp"
#include <ZXing/ReadBarcode.h>
#include <cassert>
#include <cstdio>

using namespace vox::demo;
struct Panel {
    uint8_t gray[240*240]{};
    void span(int x,int y,int n,vox::Color c) {
        assert(x>=0 && x+n<=240 && y>=0 && y<240);
        std::fill_n(gray+y*240+x,n,uint8_t(((c>>5)&63)*255/63));
    }
    void verify(const Wizard& w,int64_t now) {
        renderSetup(*this,w,now);
        for(int y=0;y<240;++y) for(int x=0;x<240;++x)
            if((x-120)*(x-120)+(y-120)*(y-120)>119*119) assert(!gray[y*240+x]);
        auto read=ZXing::ReadBarcode({gray,240,240,ZXing::ImageFormat::Lum});
        if(w.qr().empty()) assert(!read.isValid());
        else assert(read.isValid() && read.text()==w.qr());
    }
};

int main() {
    Board board;
    Wizard w(board);
    Panel panel;
    w.begin(0);
    assert(board.ap && w.step()==Step::Wifi && w.remaining(0)==300);
    const std::string first(w.qr());
    const std::string prefix="WIFI:T:WPA;S:Atrium-Vox-Setup;P:";
    assert(first.substr(0,prefix.size())==prefix && first.size()==prefix.size()+34);
    panel.verify(w,0);
    w.tick(300000000);
    assert(w.step()==Step::Expired && !board.ap && w.qr().empty());
    w.begin(0);
    assert(w.qr()!=first);
    w.cancel();
    assert(!board.ap && !board.writes);
    board.randomOK=false;
    w.begin(0);
    assert(!board.ap && w.step()==Step::Failed);
    board.randomOK=true;
    for(int failure=0;failure<3;++failure) {
        w.begin(0);
        assert(!submitDemo(w,1));
        w.phoneJoined(2);
        assert(w.qr()=="http://192.168.4.1/");
        panel.verify(w,2);
        assert(!w.submit("192.168.4.1","null","application/x-www-form-urlencoded",form,3));
        assert(!submitDemo(w,3,"ssid=incomplete") && board.ap);
        assert(submitDemo(w,4) && !board.ap && board.joining && w.qr().empty());
        assert(!submitDemo(w,5));
        if(failure==0) w.tick(20000004);
        else {
            board.connected=failure==2;
            board.storageOK=false;
            w.joined(6);
            board.storageOK=true;
        }
        assert(!board.saved && !board.joining && !board.enrolled() && !board.writes);
    }
    w.begin(0);
    w.phoneJoined(1);
    assert(submitDemo(w,2));
    board.connected=true;
    w.joined(3);
    assert(board.enrolled() && w.qr()=="https://10.1.2.3/" && w.code().empty());
    panel.verify(w,3);
    assert(!w.invite("",4) && !w.redeem("",5));
    w.tick(8000003);
    char pin[65]{};
    assert(lan::fingerprint(board.identity,pin) && w.fingerprint()==pin && w.code().empty());
    panel.verify(w,8000003);
    w.tick(24000003);
    assert(w.code().size()==10 && w.qr().empty() && w.remaining(24000003)==96);
    panel.verify(w,24000003);
    std::string firstCode(w.code());
    w.tick(40000003);
    assert(w.code().empty() && w.step()==Step::Studio);
    assert(w.redeem(firstCode,40000004) && !w.redeem(firstCode,40000005));
    assert(w.step()==Step::Paired && board.paired==1);
    w.tick(43000004);
    assert(w.step()==Step::Idle);
    w.begin(0);
    assert(!board.ap && w.step()==Step::Idle && !w.invite("voice",1));
    panel.verify(w,1);
    auto pair=[&]{
        assert(w.invite(board.cookie,0));
        assert(w.step()==Step::Studio && !board.ap);
        w.tick(8000000);
        assert(w.fingerprint()==pin);
        w.tick(24000000);
        assert(w.step()==Step::Code);
    };
    constexpr int64_t t=24000001;
    pair();
    std::string old(w.code());
    w.cancel();
    assert(!w.redeem(old,t) && w.code().empty());
    pair();
    for(int i=0;i<5;++i) assert(!w.redeem("wrong",t+i));
    assert(w.step()==Step::Expired && w.code().empty());
    pair();
    assert(!w.redeem(w.code(),120000000) && w.step()==Step::Expired);
    pair();
    board.connected=false;
    w.tick(t);
    assert(w.step()==Step::Failed && w.code().empty());
    w.begin(t);
    assert(!board.ap && w.step()==Step::Offline);
    board.connected=true;
    w.tick(t+1);
    assert(w.step()==Step::Idle);
    pair();
    ++board.stationIp;
    assert(!w.redeem(w.code(),t) && w.step()==Step::Failed);
    --board.stationIp;
    pair();
    board.storageOK=false;
    assert(!w.redeem(w.code(),t) && board.paired==1 && w.step()==Step::Failed);
    board.storageOK=true;
    pair();
    assert(!w.redeem(old,t));
    std::string code(w.code());
    assert(w.redeem(code,t+1) && !w.redeem(code,t+2));
    assert(w.step()==Step::Paired && w.code().empty() && board.paired==2 && board.writes==1);
    panel.verify(w,t+2);
    Board wifi;
    Wizard only(wifi);
    wifi.storageOK=false;
    only.begin(0);
    assert(!wifi.ap);
    wifi.storageOK=true;
    wifi.visible=false;
    only.begin(0);
    assert(!wifi.ap);
    wifi.visible=true;
    only.begin(0);
    wifi.visible=false;
    only.tick(1);
    assert(!wifi.ap && only.qr().empty());
    wifi.visible=true;
    only.begin(2);
    only.phoneJoined(3);
    assert(submitDemo(only,4,form));
    wifi.connected=true;
    only.joined(5);
    only.begin(6);
    assert(only.step()==Step::Idle && !wifi.enrolled() && !wifi.ap && wifi.saved);
    std::puts("PASS: standalone demo, three round-panel QR round trips, Wi-Fi trial, certificate and one-use pairing");
}
