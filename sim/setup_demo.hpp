#pragma once
#include "../firmware/esp32c3/main/standalone.hpp"
#include "../firmware/display/onboarding.hpp"
#include <mbedtls/entropy.h>
#include <ZXing/Version.h>
#if ZXING_VERSION_MAJOR>=3
#include <ZXing/CreateBarcode.h>
#include <ZXing/WriteBarcode.h>
#else
#include <ZXing/BitMatrix.h>
#include <ZXing/MultiFormatWriter.h>
#endif
#include <algorithm>
#include <string>
#include <stdexcept>

namespace vox::demo {
using namespace vox::setup;

// No sockets, NVS, GPIO or live Wi-Fi. All identities are disposable.
struct Board {
    mbedtls_entropy_context entropy;
    lan::Identity identity{};
    lan::Browsers browsers{};
    bool ap=false,joining=false,connected=false,saved=false;
    bool randomOK=true,storageOK=true;
    bool visible=true;
    char cookie[48]{};
    bool displayReady() const { return visible; }
    bool factoryBlank() const { return storageOK && !saved && !writes; }
    bool authorized(setup::View session) const {
        return browsers.matches(identity) && browsers.find(session)>=0;
    }
    unsigned writes=0,paired=0;
    uint32_t stationIp=0x0a010203;
    Board() { mbedtls_entropy_init(&entropy); }
    ~Board() { wipe(cookie,sizeof cookie); identity.clear(); mbedtls_entropy_free(&entropy); }
    Board(const Board&)=delete;
    bool configured() const { return saved; }
    bool enrolled() const { return identity.valid(); }
    bool online() const { return connected; }
    bool randomHex(char (&out)[33]) {
        unsigned char bytes[16]{};
        if(!randomOK || mbedtls_entropy_func(&entropy,bytes,sizeof bytes)) return false;
        lan::randomHex(bytes,out);
        wipe(bytes,sizeof bytes);
        return true;
    }
    bool startAP(setup::View password) {
        if(saved || connected || joining || password.size()!=32) return false;
        ap=true;
        return true;
    }
    void stopAP() { ap=false; }
    bool join(const Settings& candidate) {
        joining=!ap && valid(candidate);
        return joining;
    }
    void cancelJoin() { joining=connected=false; }
    bool save(const Settings& candidate) {
        if(!storageOK || !joining || !connected || !valid(candidate)) return false;
        joining=false;
        ++writes;
        saved=true;
        return true;
    }
    bool enable() {
        char token[33]{};
        bool ok=connected && saved && !ap && !enrolled() && randomHex(token) &&
            lan::issue(identity,token,mbedtls_entropy_func,&entropy,stationIp);
        wipe(token,sizeof token);
        return ok;
    }
    bool endpoint(uint32_t& ip,char (&pin)[65]) const {
        ip=stationIp;
        return connected && lan::fingerprint(identity,pin);
    }
    bool addBrowser() {
        char token[33]{};
        bool ok=storageOK && randomHex(token) && browsers.add(identity,token);
        if(ok) std::snprintf(cookie,sizeof cookie,"__Host-vox=%.32s",token);
        wipe(token,sizeof token);
        if(ok) ++paired;
        return ok;
    }
};
using Wizard=Standalone<Board>;
constexpr setup::View form="ssid=Demo&password=example-only&name=Vox&brightness=80";
constexpr setup::View withStudio="ssid=Demo&password=example-only&name=Vox&brightness=80&studio=1";
inline bool submitDemo(Wizard& w,int64_t now,setup::View body=withStudio) {
    return w.submit("192.168.4.1","http://192.168.4.1",
                    "application/x-www-form-urlencoded",body,now);
}

template<class Canvas>
void renderSetup(Canvas& screen,const Wizard& wizard,int64_t now) {
    auto step=wizard.step();
    if(!wizard.qr().empty()) {
#if ZXING_VERSION_MAJOR>=3
        auto symbol=ZXing::CreateBarcodeFromText(wizard.qr(),
            ZXing::CreatorOptions(ZXing::BarcodeFormat::QRCode,"ecLevel=M"));
        auto image=ZXing::WriteBarcodeToImage(symbol,ZXing::WriterOptions().scale(1).addQuietZones(true));
        struct Matrix {
            const ZXing::Image& image;
            int width() const { return image.width(); }
            int height() const { return image.height(); }
            bool get(int x,int y) const { return *image.data(x,y)==0; }
        } qr{image};
#else
        auto qr=ZXing::MultiFormatWriter(ZXing::BarcodeFormat::QRCode)
            .setMargin(4).setEccLevel(3).encode(std::string(wizard.qr()),0,0);
#endif
        const char* heading=step==Step::Wifi ? "1 WIFI" : step==Step::Portal ? "2 SETUP" : "3 STUDIO";
        if(!setupQr(screen,qr,heading,"SCAN DEMO"))
            throw std::runtime_error("QR too large");
        return;
    }
    if(step==Step::Verify) { setupPin(screen,wizard.fingerprint()); return; }
    if(step==Step::Code) {
        std::string code(wizard.code());
        for(char& c:code) if(c>='a' && c<='f') c-=32;
        pairingScreen(screen,wizard.host(),code,wizard.remaining(now),true);
        return;
    }
    setupDisc(screen);
    if(step==Step::Idle) {
        int height=now%4200000<120000 ? 3 : 38;
        for(int side:{-1,1}) for(int y=-height;y<=height;++y) {
            int w=int(17*std::sqrt(1.f-float(y*y)/(height*height)));
            screen.span(120+side*42-w,120+y,2*w+1,aqua);
        }
        return;
    }
    for(int side:{-1,1}) for(int y=-18;y<=18;++y) {
        int w=int(8*std::sqrt(1.f-y*y/324.f));
        screen.span(120+side*25-w,74+y,2*w+1,aqua);
    }
    const char* heading="VOX SETUP",*hint="CHECK USB";
    switch(step) {
    case Step::Joining: heading="CONNECTING"; hint="PLEASE WAIT"; break;
    case Step::Offline: heading="WIFI OFFLINE"; hint="CHECK ROUTER"; break;
    case Step::Paired: heading="PAIRED"; hint="READY"; break;
    case Step::Failed: heading="SETUP FAILED"; break;
    case Step::Expired: heading="EXPIRED"; break;
    default: break;
    }
    caption(screen,heading,119,white);
    caption(screen,hint,153,aqua);
    caption(screen,"DEMO",188,blue);
}
}
