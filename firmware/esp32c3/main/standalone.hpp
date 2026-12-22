#pragma once
#include "browsers.hpp"

namespace vox::setup {
// Buttonless display flow. Not a network API. A platform adapter
// owns the radio, HTTPS identity, storage and unpredictable random source.
enum class Step { Idle, Offline, Wifi, Portal, Joining, Studio, Verify, Code,
                  Paired, Failed, Expired };

template<class Platform>
class Standalone {
    Platform& io;
    Step page=Step::Idle;
    int64_t deadline=0;
    Settings trial{};
    bool optIn=false;
    char payload[96]{},address[16]{},pin[65]{};
    lan::Invitation proof{};
    bool portal() const { return page==Step::Wifi || page==Step::Portal; }
    bool sameEndpoint() const {
        uint32_t ip=0;
        char current[16]{},digest[65]{};
        if(!io.online() || !io.endpoint(ip,digest)) return false;
        lan::formatIp(ip,current);
        return std::memcmp(current,address,sizeof address)==0 &&
               std::memcmp(digest,pin,sizeof pin)==0;
    }
    void close(Step result) {
        if(portal()) io.stopAP();
        if(page==Step::Joining) io.cancelJoin();
        wipe(payload,sizeof payload);
        wipe(address,sizeof address);
        wipe(pin,sizeof pin);
        wipe(&trial,sizeof trial);
        proof.clear();
        optIn=false;
        deadline=0;
        page=result;
    }
    void studio(int64_t now) {
        uint32_t ip=0;
        if(!io.endpoint(ip,pin) || !lan::privateAddress(ip) || pin[64] || std::strlen(pin)!=64) {
            close(Step::Failed);
            return;
        }
        lan::formatIp(ip,address);
        std::snprintf(payload,sizeof payload,"https://%s/",address);
        page=Step::Studio;
        deadline=now+120000000;
    }
public:
    explicit Standalone(Platform& p):io(p) {}
    Standalone(const Standalone&)=delete;
    ~Standalone() { cancel(); }
    Step step() const { return page; }
    View qr() const { return page==Step::Studio || portal() ? View(payload) : View{}; }
    View fingerprint() const { return page==Step::Verify ? View(pin) : View{}; }
    View host() const { return address; }
    View code() const { return page==Step::Code ? View(proof.code,sizeof proof.code) : View{}; }
    unsigned remaining(int64_t now) const {
        return deadline>now ? unsigned((deadline-now+999999)/1000000) : 0;
    }
    void cancel() { close(Step::Idle); }
    // Monotonic microseconds. The display loop must tick before each draw.
    void tick(int64_t now) {
        if(deadline && !io.displayReady()) { close(Step::Failed); return; }
        if(deadline && now>=deadline) close(page==Step::Paired ? Step::Idle : Step::Expired);
        if(page==Step::Studio || page==Step::Verify || page==Step::Code) {
            if(!sameEndpoint()) { close(Step::Failed); return; }
            // Repeat the address, fingerprint and proof without extending
            // the invitation. Issue nothing until the first code screen.
            int64_t phase=(now-(deadline-120000000))%40000000;
            page=phase<8000000 ? Step::Studio : phase<24000000 ? Step::Verify : Step::Code;
            if(page==Step::Code && !proof.attempts) {
                char random[33]{};
                if(io.randomHex(random) && !random[32]) proof.arm(View(random,32),now);
                wipe(random,sizeof random);
                if(!proof.attempts) { close(Step::Failed); return; }
                proof.until=deadline;
            }
        }
        if((page==Step::Offline || page==Step::Idle) && io.configured())
            page=io.online() ? Step::Idle : Step::Offline;
    }
    // Boot only. An unreadable profile is not a blank device.
    void begin(int64_t now) {
        cancel();
        if(io.configured()) {
            tick(now);
            return;
        }
        if(!io.factoryBlank() || !io.displayReady() || io.online() || io.enrolled()) {
            close(Step::Failed); return;
        }
        char password[33]{};
        bool ok=io.randomHex(password);
        for(unsigned i=0;i<32;++i) if(hex(password[i])<0) ok=false;
        if(!ok || password[32] || !io.startAP(password)) {
            wipe(password,sizeof password);
            io.stopAP();
            close(Step::Failed);
            return;
        }
        std::snprintf(payload,sizeof payload,"WIFI:T:WPA;S:%s;P:%.32s;;",setupSsid,password);
        wipe(password,sizeof password);
        page=Step::Wifi;
        deadline=now+300000000;
    }
    void phoneJoined(int64_t now) {
        tick(now);
        if(page!=Step::Wifi) return;
        wipe(payload,sizeof payload);
        std::strcpy(payload,"http://192.168.4.1/");
        page=Step::Portal;
    }
    bool submit(View hostHeader,View origin,View type,View body,int64_t now) {
        tick(now);
        if(page!=Step::Portal || !allowed(hostHeader,origin,type) || body.size()>maxBody) return false;
        constexpr View consent="&studio=1";
        bool enable=body.size()>=consent.size() && body.substr(body.size()-consent.size())==consent;
        if(enable) body.remove_suffix(consent.size());
        if(!parse(body,trial)) return false;
        optIn=enable;
        io.stopAP();
        wipe(payload,sizeof payload);
        page=Step::Joining;
        deadline=now+20000000;
        if(!io.join(trial)) { close(Step::Failed); return false; }
        return true;
    }
    void joined(int64_t now) {
        tick(now);
        if(page!=Step::Joining) return;
        if(!accept(trial,io.online(),[&](const Settings& s){ return io.save(s); })) {
            close(Step::Failed);
            return;
        }
        wipe(&trial,sizeof trial);
        // The station now owns the saved connection; cleanup must not
        // cancel it, even when HTTPS is declined or enrollment fails.
        page=Step::Idle;
        if(!optIn) { close(Step::Idle); return; }
        if(!io.displayReady() || !io.enable()) { close(Step::Failed); return; }
        studio(now);
    }
    // Only the authenticated Studio handler may supply this session.
    bool invite(View session,int64_t now) {
        tick(now);
        if(!io.configured() || !io.online() || !io.displayReady() || !io.authorized(session)) return false;
        cancel();
        studio(now);
        return page==Step::Studio;
    }
    // A real adapter must serialize this with display events and call it
    // only after HTTPS peer, host and origin checks. No token in the URL.
    bool redeem(View input,int64_t now) {
        tick(now);
        if(!proof.attempts) return false;
        if(!proof.redeem(input,now)) {
            if(!proof.attempts) close(Step::Expired);
            return false;
        }
        bool ok=io.addBrowser();
        close(ok ? Step::Paired : Step::Failed);
        if(ok) deadline=now+3000000;
        return ok;
    }
};
}
