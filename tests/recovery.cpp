// Host-only stand-ins. No network, flash, credentials or application images.
#include "../firmware/esp32c3/main/studio.hpp"
#include "../firmware/esp32c3/main/studio_assets.hpp"
#include <atomic>
#include <cassert>
#include <map>
#include <string>
#include <utility>
using namespace vox::setup;

constexpr int ESP_OK=0,ESP_FAIL=-1,MALLOC_CAP_8BIT=1;
enum esp_ota_img_states_t { Absent, ESP_OTA_IMG_VALID, ESP_OTA_IMG_PENDING_VERIFY, Unknown, Invalid };
struct Partition { unsigned address,size; };
using esp_partition_t=Partition;
Partition a{0x10000,0x1f0000},b{0x200000,0x1f0000};
const Partition *running=&a,*selected=&a,*target=&b;
using esp_ota_handle_t=int;
using esp_timer_handle_t=void*;
struct esp_timer_create_args_t { void (*callback)(void*); const char* name; };
int begins=0,starts=0,marks=0;
int64_t nowUs=0;
int64_t esp_timer_get_time() { return nowUs; }
void esp_restart() { assert(false); }
void vTaskDelay(int) { assert(false); }
unsigned pdMS_TO_TICKS(unsigned n) { return n/10; }
int created=0,armed=0;
int esp_timer_create(const esp_timer_create_args_t* args,void**) {
    assert(args->callback && View(args->name)=="vox-trial");
    ++created;
    return ESP_OK;
}
int esp_timer_start_once(void*,int64_t us) { assert(us==90000000); ++armed; return ESP_OK; }
void esp_timer_stop(void*) {}
void esp_timer_delete(void*) {}
int esp_ota_mark_app_valid_cancel_rollback() { ++marks; return ESP_OK; }
auto esp_ota_get_running_partition() { return running; }
auto esp_ota_get_boot_partition() { return selected; }
auto esp_ota_get_next_update_partition(void*) { return target; }
int esp_ota_begin(const Partition* p,size_t length,int*) {
    assert(p==&b && length==512);
    ++begins;
    return ESP_FAIL; // No handle, no erase. Even the positive target check stops here.
}

// The record order is physical sector order. A stale lower VALID record
// does not say whether its application is complete.
struct Record { unsigned seq; esp_ota_img_states_t state; bool integrity=true; };
constexpr Record A{7,ESP_OTA_IMG_VALID},B{6,ESP_OTA_IMG_VALID},empty{0,Absent};
Record records[2];
bool stateReadable=true;
int readState(const Partition* p,esp_ota_img_states_t* state) {
    assert(p==running); // No alternate state lookup on boot or in the writer.
    if (!stateReadable) return ESP_FAIL;
    for (auto r:records) if (r.seq && (r.seq%2)==unsigned(p==&a)) {
        if (r.state==Unknown) return ESP_FAIL;
        *state=r.state;
        return ESP_OK;
    }
    return ESP_FAIL;
}

// Observe the actual boot check once. A later successful state query must
// not silently replace a failed boot read. Selection is a separate double.
struct BootRead {
    const Partition *active=nullptr,*boot=nullptr;
    int result=ESP_FAIL;
    esp_ota_img_states_t state=Unknown;

    View status() const {
        if (!active || result!=ESP_OK) return "state unavailable";
        if (active!=&a) return "not running A";
        if (!boot) return "selection unavailable";
        if (boot!=active) return "selection mismatch";
        if (state==ESP_OTA_IMG_PENDING_VERIFY) return "pending verification";
        if (state!=ESP_OTA_IMG_VALID) return "A not confirmed";
        return "running = selected = A, state VALID";
    }
};
BootRead* observing=nullptr;
int stateReads=0;
int esp_ota_get_state_partition(const Partition* p,esp_ota_img_states_t* state) {
    ++stateReads;
    const int result=readState(p,state);
    if (observing) {
        assert(!observing->active);
        observing->active=p;
        observing->result=result;
        if (result==ESP_OK) observing->state=*state;
    }
    return result;
}

#include "shared.inc"
using namespace vox::update;
#ifdef VOX_RECOVERY_REVIEW
static_assert(sizeof releaseKey==1 && releaseKey[0]==0 && releaseNumber==1);
constexpr bool review=true;
#else
constexpr bool review=false;
#endif

using esp_err_t=int;
struct httpd_req_t {
    const char* uri;
    void* user_ctx=this;
    std::string status="200",body{};
    size_t content_len=0,consumed=0;
    int replies=0;
    std::string type="text/html";
    std::map<std::string,std::string> headers{};
};
int httpd_resp_sendstr(httpd_req_t* r,const char* s) { ++r->replies; r->body=s; return ESP_OK; }
void httpd_resp_set_status(httpd_req_t* r,const char* s) { r->status=s; }
void httpd_resp_set_hdr(httpd_req_t* r,const char* key,const char* value) { r->headers[key]=value; }
void httpd_resp_set_type(httpd_req_t* r,const char* value) { r->type=value; }
constexpr View editBody="name=Comet&brightness=60&profile=0&theme=0&pack=0&view=0&volume=75"
                        "&eco=0&actuarius=1&inbox=1&planner=1&enabled=1023";
constexpr View joinBody="ssid=Synthetic&password=--------&name=Comet&brightness=60";
int httpd_req_get_hdr_value_str(httpd_req_t* req,const char* name,char* out,size_t n) {
    const char* value="application/x-www-form-urlencoded";
    if (View(name)!="Content-Type") {
        assert(!req->user_ctx && (View(name)=="Host" || View(name)=="Origin"));
        value=View(name)=="Host" ? "192.168.4.1" : "http://192.168.4.1";
    }
    assert(n>std::strlen(value));
    std::strcpy(out,value);
    return ESP_OK;
}
int httpd_req_recv(httpd_req_t* req,char* out,size_t n) {
    const View body=View(req->uri)=="/join" ? joinBody : editBody;
    assert(!req->consumed && n==body.size());
    std::memcpy(out,body.data(),n);
    req->consumed=n;
    return int(n);
}
int esp_wifi_sta_get_rssi(int*) { return ESP_FAIL; }
unsigned heap_caps_get_free_size(int) { return 64; }
unsigned heap_caps_get_minimum_free_size(int) { return 32; }
unsigned heap_caps_get_largest_free_block(int) { return 16; }
Stored saved;
bool editing=false;
const char page[]="Setup";
#ifndef VOX_RECOVERY_REVIEW
const char *script="",*studio="";
#endif
bool connected=true;
constexpr int events=0,online=1,sta=0;
int xEventGroupGetBits(int) { return connected ? online : 0; }
Health::Link observeLink(bool) { return {connected,false}; }
struct Server {
    using Handler=int (*)(httpd_req_t*);
    Handler get=nullptr,post=nullptr;
    int posts=0,auth=0;
    bool provisioned=true,allowed=true,paired=true;
    bool permitted(httpd_req_t* req,bool write) {
        if (write) {
            assert(View(req->uri)=="/settings");
            ++posts;
        }
        return allowed;
    }
    bool authenticated(httpd_req_t*) { ++auth; return paired; }
    int session(httpd_req_t*,int) { assert(false); return ESP_FAIL; }
    bool running() { return get!=nullptr; }
    bool enabled() { return provisioned; }
    void stop() { get=nullptr; }
    void start(int,Handler handler,Handler writer) { ++starts; get=handler; post=writer; }
} localServer;
#include "get.inc"

namespace vox::update {
enum class Result { Storage, Staged };
Result upload(httpd_req_t*) { assert(false); return Result::Storage; }
}
// Only the extracted handler's preferences callback. Do not blanket-gate
// the shared profile writer, USB setup, access revocation or OTA.
namespace edits {
int store=0,markers=0;
Settings trial;
std::atomic<bool> submitted=false;
unsigned xTaskGetTickCount() { return 0; }
bool persist(const Stored& proposed) {
    assert(View(proposed.network.name)=="Comet" && proposed.network.brightness==60);
    assert(valid(proposed.network));
    ++markers;
    return false; // No policy in this double and never a real write.
}
#include "post.inc"
}
using edits::receive;
#include "recovery_assets.hpp"

void station(bool& attempted,bool displayOK) {
    #include "station.inc"
}
BootRead startup() {
    trial=false;
    staged=false;
    health={};
    localServer={};
    BootRead snapshot;
    snapshot.boot=esp_ota_get_boot_partition();
    observing=&snapshot;
    #include "start.inc"
    observing=nullptr;
    assert(snapshot.active==running);
    bool attempted=false;
    station(attempted,displayOK);
    station(attempted,displayOK);
    return snapshot;
}

BootRead management(const char* scenario=nullptr,bool pending=false) {
    const int before=starts;
    const auto snapshot=startup();
    assert(trial==pending && localServer.running() && starts==before+1);
    for (const char* path:{"/settings","/diagnostics","/firmware"}) {
        httpd_req_t req{path};
        localServer.allowed=false;
        assert(localServer.get(&req)==ESP_FAIL && req.body.empty());
        localServer.allowed=true;
        localServer.paired=false;
        assert(localServer.get(&req)==ESP_OK && req.status=="401 Unauthorized" &&
               req.body=="Pair this browser.");
        localServer.paired=true;
        httpd_req_t fresh{path};
        assert(localServer.get(&fresh)==ESP_OK && fresh.status=="200");
        if (View(path)=="/firmware") {
            const bool reported=fresh.body.find(R"("release":1,"trial":true,)")!=std::string::npos;
            const bool quiet=fresh.body.find(R"("release":1,"trial":false,)")!=std::string::npos;
            assert(reported!=quiet && reported==pending);
            if (scenario)
                std::printf("Simulated boot | %s | GET trial=%s | %s\n",scenario,
                            reported ? "true" : "false",snapshot.status().data());
        } else {
            const char* expected=View(path)=="/settings" ? R"("name":"Orbit")" : R"("release":1,"slot":"A")";
            assert(fresh.body.find(expected)!=std::string::npos);
        }
    }
    assert(!marks && !begins);
    return snapshot;
}

// One handler invocation, not a radio, USB session or provisioning attempt.
void settingsPost(View route,View state) {
    const bool remote=route=="LAN",setup=route=="Setup";
    const bool pending=state=="pending",failed=state=="unreadable";
    const bool transition=pending || state=="staged";
    assert(transition || failed || state=="valid");
    assert(remote || (!transition && (setup || route=="Studio")));
    records[0]=pending || failed ? Record{7,ESP_OTA_IMG_PENDING_VERIFY} : A;
    records[1]=empty;
    std::strcpy(saved.network.name,"Orbit");
    std::strcpy(saved.network.ssid,"Synthetic");
    std::memset(saved.network.password,'-',8);
    assert(loaded(saved,sizeof saved));
    stateReadable=!failed;
    const auto boot=management(nullptr,pending);
    stateReadable=true; // A later read could succeed. Do not retry the boot check.
    assert(boot.active==&a && boot.boot==&a && (boot.result==ESP_OK)==!failed);
    if (!failed) assert(boot.state==(pending ? ESP_OTA_IMG_PENDING_VERIFY : ESP_OTA_IMG_VALID));
    assert(created==int(pending) && armed==int(pending) && !staged);
    staged=state=="staged"; // Inject a pre-existing transition, never an update.
    editing=!remote && !setup;
    const int auth=localServer.auth;
    httpd_req_t req{setup ? "/join" : "/settings"};
    if (!remote) req.user_ctx=nullptr;
    req.content_len=setup ? joinBody.size() : editBody.size();
    int result=remote ? localServer.post(&req) : receive(&req);
    assert(localServer.posts==int(remote) && localServer.auth==auth+int(remote));
    assert(staged==(state=="staged") && trial==pending && !marks && !begins);
    assert(stateReads==1 && req.consumed==(transition ? 0 : req.content_len));
    const bool refused=review && failed && !setup;
    assert(edits::markers==int(!transition && !refused && !setup));
    assert(edits::submitted==setup && req.replies==int(!refused));
    assert(View(saved.network.name)=="Orbit" && saved.network.brightness==100);
    if (transition) assert(result==ESP_FAIL && req.status=="409 Conflict");
    else if (refused) assert(result==ESP_FAIL && req.body.empty());
    else if (setup) assert(result==ESP_OK && View(edits::trial.name)=="Comet");
    else assert(result==ESP_OK && req.status=="500 Internal Server Error");
    if (!setup) {
        httpd_req_t after{"/settings"};
        if (!remote) after.user_ctx=nullptr;
        assert((remote ? localServer.get(&after) : form(&after))==ESP_OK &&
               after.status=="200" && after.body.find(R"("name":"Orbit")")!=std::string::npos);
    }
    std::printf("No-write | %s %s %s | arm=%d | %s | marker=%d\n",
                review ? "review" : "ordinary",route.data(),state.data(),armed,
                req.replies ? req.status.c_str() : "no application reply",edits::markers);
}

// Test-only evidence oracle, not an endpoint or a condition on management.
// Tokens stand for independent scope, stable measurement brackets and audits.
// B loss needs positive evidence; unreadable is not the same as incomplete.
enum class Alternate { Intact, Incomplete, Unreadable };
struct Scope { unsigned board,boot,route,challenge; };
struct Evidence {
    Scope scope{11,2,13,41};
    unsigned start=31,end=31,measuredA=17,measuredB=16;
    // Independent historical B winner and intact predecessor A, not
    // inferred from a current GET, the current sector pair or a version.
    Scope baseline{11,1,13,40};
    unsigned previousA=15,previousB=16;
    bool prior=true,layout=true;
    Alternate alternate=Alternate::Intact;
};
bool corroborated(const Evidence& e) {
    if (!e.prior || e.baseline.board!=11 || e.baseline.boot!=1 ||
        e.baseline.route!=13 || e.baseline.challenge!=40 ||
        e.previousA!=15 || e.previousB!=16 ||
        !e.layout || e.scope.board!=11 || e.scope.boot!=2 ||
        e.scope.route!=13 || e.scope.challenge!=41 || !e.start || e.start!=e.end ||
        running!=&a || selected!=&a || e.measuredA!=17) return false;
    esp_ota_img_states_t state{};
    if (esp_ota_get_state_partition(running,&state)!=ESP_OK || state!=ESP_OTA_IMG_VALID) return false;
    auto first=records[0],other=records[1];
    if (other.seq==A.seq) std::swap(first,other);
    if (!first.integrity || !other.integrity || first.seq!=A.seq ||
        first.state!=ESP_OTA_IMG_VALID) return false;
    const bool old=other.seq==B.seq && other.state==ESP_OTA_IMG_VALID;
    if (e.alternate==Alternate::Intact) return old && e.measuredB==e.previousB;
    return e.alternate==Alternate::Incomplete && !e.measuredB &&
           (old || (!other.seq && other.state==Absent));
}

void evidenceAndManagement() {
    std::puts("Offline doubles only. GET trial=false: No trial reported. "
              "Running firmware validity and recovery are unconfirmed.");
    std::strcpy(saved.network.name,"Orbit");
    for (int reversed:{0,1}) {
        records[reversed]=A;
        auto& other=records[1-reversed];
        other=B;
        Evidence e;
        assert(corroborated(e));
        management();
        ++e.measuredB;
        assert(!corroborated(e));
        --e.measuredB;
        e.alternate=Alternate::Incomplete;
        assert(!corroborated(e)); // contradictory intact measurement
        e.measuredB=0;
        for (auto r:{B,empty}) {
            other=r;
            assert(corroborated(e));
            const char* scenario=r.seq ? "incomplete B, stale record" : "incomplete B, no record";
            const auto snapshot=management(reversed ? nullptr : scenario);
            assert(snapshot.status()=="running = selected = A, state VALID");
        }
        e.alternate=Alternate::Unreadable;
        assert(!corroborated(e));
        e.alternate=Alternate::Incomplete;
        for (auto field:{&e.scope.board,&e.scope.boot,&e.scope.route,&e.scope.challenge,
                         &e.baseline.board,&e.baseline.boot,&e.baseline.route,&e.baseline.challenge,
                         &e.previousA,&e.previousB,
                         &e.end,&e.measuredA}) {
            ++*field;
            assert(!corroborated(e));
            --*field;
        }
        e.layout=false;
        assert(!corroborated(e));
        e.layout=true;
        e.prior=false;
        assert(!corroborated(e));
        management(); // No history is not a reason to block authenticated reads.
        e.prior=true;
        selected=&b;
        assert(!corroborated(e));
        const auto mismatch=management(reversed ? nullptr : "running A, selected B");
        assert(mismatch.status()=="selection mismatch");
        selected=nullptr;
        assert(management().status()=="selection unavailable");
        selected=&a;
        assert(mismatch.status()=="selection mismatch");
        running=&b;
        assert(!corroborated(e));
        other=B;
        selected=&b;
        assert(startup().status()=="not running A");
        selected=&a;
        running=&a;
        for (auto bad:{A,Record{8,ESP_OTA_IMG_VALID},Record{6,Unknown},Record{6,ESP_OTA_IMG_VALID,false}}) {
            other=bad;
            assert(!corroborated(e));
        }
    }
    records[0]=empty;
    records[1]=A;
    stateReadable=false;
    Evidence uncertain;
    uncertain.measuredB=0;
    uncertain.alternate=Alternate::Incomplete;
    assert(!corroborated(uncertain));
    const auto failed=management("failed active read");
    assert(failed.status()=="state unavailable");
    stateReadable=true;
    assert(corroborated(uncertain));
    assert(failed.status()=="state unavailable");
    assert(management().status()=="running = selected = A, state VALID");
    records[1]={7,Invalid};
    assert(management().status()=="A not confirmed");
    records[1]=A;
    connected=false;
    startup();
    assert(!localServer.running());
    connected=true;
    bool attempted=false;
    localServer.provisioned=false;
    station(attempted,true);
    assert(!localServer.running());
    records[1]={7,ESP_OTA_IMG_PENDING_VERIFY};
    const auto pending=management("unconfirmed A",true);
    assert(pending.status()=="pending verification");
    assert(trial && !marks && !corroborated(uncertain));
    nowUs=14999999;
    station(attempted,true);
    assert(trial && !marks);
    ++nowUs;
    station(attempted,true);
    assert(!trial && marks==1 && !begins);
    assert(pending.status()=="pending verification"); // Boot, not a later observation.
}

void writerOnly() {
    // Direct unit test only. No path from GET or an accepted update.
    auto check=[](bool reached) {
        const int before=begins;
        assert(!PartitionWriter{}.begin(512));
        assert(begins==before+int(reached));
    };
    records[0]=A;
    for (auto r:{B,empty}) { records[1]=r; check(true); }
    for (auto s:{Unknown,ESP_OTA_IMG_PENDING_VERIFY}) { records[0]={7,s}; check(false); }
    records[0]=A;
    selected=&b; check(false);
    selected=nullptr; check(false);
    selected=&a;
    target=&a; check(false);
    target=nullptr; check(false);
    target=&b;
    --b.size; check(false); ++b.size;
    --a.size; check(false); ++a.size;
    records[1]=B;
    running=selected=&b;
    target=&a;
    check(false);
}

// The ordinary OTA compatibility predicate sees bytes, not filenames.
void identity() {
    auto accepts=[](const char* path) {
        Byte prefix[prefixSize]{};
        auto* file=std::fopen(path,"rb");
        assert(file && std::fread(prefix,1,sizeof prefix,file)==sizeof prefix);
        assert(std::fgetc(file)==EOF && std::fclose(file)==0);
        return compatible(prefix,1);
    };
    assert(accepts("vox_recovery_review.bin"));
    assert(!accepts("vox_ota.bin"));
}

int main(int argc,char** argv) {
    if (argc==3 && View(argv[1])=="--assets") {
        assets::check(argv[2]);
        return 0;
    }
    if (argc==3) {
        settingsPost(argv[1],argv[2]);
        return 0;
    }
    assert(argc==1);
    identity();
    evidenceAndManagement();
    writerOnly();
    std::puts("PASS: real GET and station branches, simulated B loss in both record orders, "
              "separate evidence, writer and descriptor controls");
}
