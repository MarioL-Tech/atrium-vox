#include "studio.hpp"
#include "studio_assets.hpp"
#include "esp_heap_caps.h"
#include "driver/usb_serial_jtag.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include <atomic>
#ifdef VOX_LAN
#include "lan_server.hpp"
#endif
#ifdef VOX_OTA
#include "ota.hpp"
#endif
#ifdef VOX_DISPLAY_FIRST
#include "gc9a01_c3.hpp"
#elif defined(VOX_EYES_REVIEW)
#include "eyes_review_c3.hpp"
#endif

#if !CONFIG_IDF_TARGET_ESP32C3 || !CONFIG_ESP_CONSOLE_NONE || !CONFIG_LOG_DEFAULT_LEVEL_NONE
#error "Wi-Fi setup needs its separate C3 configuration with console and logging disabled"
#endif
#if CONFIG_ESP_COREDUMP_ENABLE || CONFIG_ESP_WIFI_NVS_ENABLED
#error "Wi-Fi setup requires core dumps and automatic Wi-Fi storage disabled"
#endif

namespace {
using namespace vox::setup;
constexpr auto usbWait=pdMS_TO_TICKS(250);
constexpr EventBits_t online=1, stopped=2;
EventGroupHandle_t events;
#ifdef VOX_OTA
constexpr EventBits_t interrupted=4;
vox::update::Health::Link observeLink(bool consume) {
    // ClearBits returns the snapshot from before clearing, under one lock.
    const auto bits=consume ? xEventGroupClearBits(events,interrupted) : xEventGroupGetBits(events);
    return {bool(bits&online),bool(bits&interrupted)};
}
#endif
nvs_handle_t store;
Stored saved;
Settings trial;
bool editing=false;
esp_netif_t* sta=nullptr;
#ifdef VOX_LAN
lan::Server localServer;
#endif
#ifdef VOX_EYES_REVIEW
// Only the application task may review or act. No HTTP, USB or paired
// browser handler supplies an owner action. Never share the boot renderer.
struct EyesBoard : vox::eyes::Measurement {
    TaskHandle_t task=nullptr;
    bool stable() const {
        const auto link=observeLink(false);
        return task==xTaskGetCurrentTaskHandle() && !vox::update::trial &&
               !vox::update::staged && localServer.running() && link.online && !link.interrupted;
    }
} eyesBoard;
vox::C3DisplayBus eyesBus;
vox::eyes::Candidate<vox::C3DisplayBus,EyesBoard> eyes(eyesBus,eyesBoard);
bool activateEyes() { return eyes.activate(); }
#endif
std::atomic<bool> submitted{false};
extern const char page[] asm("_binary_setup_html_start");
#ifndef VOX_RECOVERY_REVIEW
extern const char studio[] asm("_binary_studio_html_start");
extern const char script[] asm("_binary_studio_js_start");
#endif

void status(const char* line) {
    usb_serial_jtag_write_bytes(line,std::strlen(line),usbWait);
}
void report(bool configured,const char* nonce) {
    esp_netif_ip_info_t info{};
    bool connected=configured && (xEventGroupGetBits(events)&online) &&
        esp_netif_is_netif_up(sta) && esp_netif_get_ip_info(sta,&info)==ESP_OK && info.ip.addr;
    char line[112];
    std::snprintf(line,sizeof line,"VOX:STATUS:%s:%s:%u:%u\n",nonce,
        !configured ? "EMPTY" : connected ? "ONLINE" : "OFFLINE",
        unsigned(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT)));
    status(line);
}
[[noreturn]] void halt() {
    status("VOX:ERROR\n");
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}
void check(esp_err_t result) {
    if (result!=ESP_OK) halt();
}

void event(void*,esp_event_base_t base,int32_t id,void*) {
    if (base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) xEventGroupSetBits(events,online);
    if (base!=WIFI_EVENT) return;
    if (id==WIFI_EVENT_STA_DISCONNECTED || id==WIFI_EVENT_STA_STOP) {
        xEventGroupClearBits(events,online);
#ifdef VOX_OTA
        // The default event loop serializes this with GOT_IP. Readers in
        // the gap see offline; a later GOT_IP must not erase the loss.
        xEventGroupSetBits(events,interrupted);
#endif
    }
    if (id==WIFI_EVENT_STA_STOP || id==WIFI_EVENT_AP_STOP)
        xEventGroupSetBits(events,stopped);
}

void stopRadio() {
    xEventGroupClearBits(events,stopped);
    check(esp_wifi_stop());
    if (!(xEventGroupWaitBits(events,stopped,pdTRUE,pdFALSE,pdMS_TO_TICKS(3000))&stopped))
        halt();
    xEventGroupClearBits(events,online);
}

void station(const Settings& profile) {
    wifi_config_t cfg{};
    std::memcpy(cfg.sta.ssid,profile.ssid,std::strlen(profile.ssid));
    std::memcpy(cfg.sta.password,profile.password,std::strlen(profile.password));
    cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    check(esp_wifi_set_mode(WIFI_MODE_STA));
    auto result=esp_wifi_set_config(WIFI_IF_STA,&cfg);
    wipe(&cfg,sizeof cfg);
    check(result);
    check(esp_wifi_start());
    check(esp_wifi_connect());
}

bool persist(const Stored& s) {
    return nvs_set_blob(store,"profile",&s,sizeof s)==ESP_OK && nvs_commit(store)==ESP_OK;
}

esp_err_t reply(httpd_req_t* req,const char* text) {
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"Content-Security-Policy",
        "default-src 'none'; style-src 'unsafe-inline'; script-src 'self'; connect-src 'self'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    return httpd_resp_sendstr(req,text);
}
esp_err_t form(httpd_req_t* req) {
    const bool remote=req->user_ctx!=nullptr;
#ifdef VOX_LAN
    if (remote) {
        if (!localServer.permitted(req,false)) return ESP_FAIL;
        if ((View(req->uri)=="/settings" || View(req->uri)=="/firmware" ||
             View(req->uri)=="/diagnostics") &&
            !localServer.authenticated(req)) {
            httpd_resp_set_status(req,"401 Unauthorized");
            return reply(req,"Pair this browser.");
        }
        if (View(req->uri)=="/diagnostics") {
            int rssi=0;
            bool signal=esp_wifi_sta_get_rssi(&rssi)==ESP_OK;
            char info[240];
            unsigned version=0;
            const char* slot="USB";
#ifdef VOX_OTA
            version=releaseNumber;
            slot=esp_ota_get_running_partition()->address==0x10000 ? "A" : "B";
#endif
            std::snprintf(info,sizeof info,
                "{\"release\":%u,\"slot\":\"%s\",\"uptime\":%lu,\"free\":%u,"
                "\"minimum\":%u,\"largest\":%u,\"rssi\":%d}",version,slot,
                static_cast<unsigned long>(esp_timer_get_time()/1000000),
                unsigned(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
                unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT)),
                unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),signal ? rssi : 0);
            httpd_resp_set_type(req,"application/json");
            return reply(req,info);
        }
#ifdef VOX_OTA
        if (View(req->uri)=="/firmware") {
            char info[112];
            std::snprintf(info,sizeof info,"{\"release\":%u,\"trial\":%s,\"max\":%u}",
                releaseNumber,vox::update::trial ? "true" : "false",
                unsigned(vox::update::slot+vox::update::headerSize));
            httpd_resp_set_type(req,"application/json");
            return reply(req,info);
        }
#endif
    }
#endif
    char host[24]{};
    if (!remote && (httpd_req_get_hdr_value_str(req,"Host",host,sizeof host)!=ESP_OK ||
        View(host)!="192.168.4.1")) return ESP_FAIL;
    if (!remote && !editing) return reply(req,page);
    if (View(req->uri)==VOX_STUDIO_SCRIPT_PATH) {
        httpd_resp_set_type(req,"application/javascript");
        return reply(req,script);
    }
    if (View(req->uri)=="/settings") {
        char json[256];
        if (!format(preferences(saved),json,sizeof json)) return ESP_FAIL;
#ifdef VOX_OTA
        if (remote) httpd_resp_set_hdr(req,"X-Vox-OTA","1");
#endif
        httpd_resp_set_type(req,"application/json");
        return reply(req,json);
    }
    return reply(req,studio);
}
esp_err_t receive(httpd_req_t* req) {
    const bool remote=req->user_ctx!=nullptr;
#ifdef VOX_LAN
    if (remote && View(req->uri)=="/session") {
        if (!localServer.permitted(req,true)) return ESP_FAIL;
#ifdef VOX_OTA
        if (vox::update::trial || vox::update::staged) {
            httpd_resp_set_status(req,"409 Conflict");
            return reply(req,"Firmware transition in progress.");
        }
#endif
        return localServer.session(req,store);
    }
#endif
    char host[24]{},origin[32]{},type[64]{};
    if (!req->content_len ||
        httpd_req_get_hdr_value_str(req,"Content-Type",type,sizeof type)!=ESP_OK) return ESP_FAIL;
    if (remote) {
#ifdef VOX_LAN
        if (!localServer.permitted(req,true)) return ESP_FAIL;
        if (!localServer.authenticated(req)) {
            httpd_resp_set_status(req,"401 Unauthorized");
            reply(req,"Pair this browser.");
            return ESP_FAIL;
        }
#ifdef VOX_OTA
        if (vox::update::trial || vox::update::staged) {
            httpd_resp_set_status(req,"409 Conflict");
            reply(req,"Firmware transition in progress.");
            return ESP_FAIL;
        }
        if (View(req->uri)=="/firmware") {
            if (View(type)!="application/octet-stream") return ESP_FAIL;
#ifdef VOX_EYES_REVIEW
            if (!eyes.beginUpdate()) {
                httpd_resp_set_status(req,"409 Conflict");
                reply(req,"Firmware transition in progress.");
                return ESP_FAIL;
            }
#endif
            auto result=vox::update::upload(req);
            if (result!=vox::update::Result::Staged) {
                httpd_resp_set_status(req,result==vox::update::Result::Storage ?
                    "500 Internal Server Error" : "400 Bad Request");
                reply(req,"Update rejected.");
                return ESP_FAIL; // unread request body must not enter the next request
            }
            auto sent=reply(req,"Staged");
            vox::update::staged=true;
            return sent;
        }
#endif
        if (View(type)!="application/x-www-form-urlencoded") return ESP_FAIL;
#else
        return ESP_FAIL;
#endif
    } else if (submitted.load() ||
               httpd_req_get_hdr_value_str(req,"Host",host,sizeof host)!=ESP_OK ||
               httpd_req_get_hdr_value_str(req,"Origin",origin,sizeof origin)!=ESP_OK ||
               !allowed(host,origin,type)) return ESP_FAIL;
    if (req->content_len>maxBody) return ESP_FAIL;
    char body[maxBody]{};
    size_t read=0;
    const auto start=xTaskGetTickCount();
    while (read<req->content_len && xTaskGetTickCount()-start<pdMS_TO_TICKS(5000)) {
        int n=httpd_req_recv(req,body+read,req->content_len-read);
        if (n<=0) break;
        read+=n;
    }
    Preferences prefs;
    const bool ok=read==req->content_len && ((remote || editing) ?
        parsePreferences(View(body,read),prefs) : parse(View(body,read),trial));
    wipe(body,sizeof body);
    if (!ok) {
        httpd_resp_set_status(req,"400 Bad Request");
        return reply(req,"Invalid settings. Return to setup and check lengths and characters.");
    }
#ifdef VOX_RECOVERY_REVIEW
    // LAN and temporary Studio preferences only, never Setup or revocation.
    // No storage attempt or new receipt. A missing reply remains unconfirmed.
    if ((remote || editing) && !vox::update::initialStateReadable) return ESP_FAIL;
#endif
    if ((remote || editing) && !savePreferences(saved,prefs,persist)) {
        httpd_resp_set_status(req,"500 Internal Server Error");
        return reply(req,"Storage error. Check the device before retrying.");
    }
    if (remote) return reply(req,"Saved.");
    auto result=reply(req,editing ? "Saved. The device will reconnect to Wi-Fi." :
        "Testing connection. Rejoin your home Wi-Fi. Check the Vox display or USB setup page for the result.");
    submitted.store(true);
    return result;
}

bool portal(Pairing& pairing) {
    editing=pairing.request==Request::Studio;
    wifi_config_t cfg{};
    std::memcpy(cfg.ap.ssid,setupSsid,sizeof setupSsid);
    std::memcpy(cfg.ap.password,pairing.key,32);
    pairing.clear();
    cfg.ap.max_connection=1;
    cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
    cfg.ap.channel=1;
    check(esp_wifi_set_mode(WIFI_MODE_AP));
    auto result=esp_wifi_set_config(WIFI_IF_AP,&cfg);
    wipe(&cfg,sizeof cfg);
    check(result);
    check(esp_wifi_start());

    submitted.store(false);
    httpd_config_t config=HTTPD_DEFAULT_CONFIG();
    config.stack_size=6144;
    config.max_open_sockets=3;
    config.lru_purge_enable=true;
    config.recv_wait_timeout=3;
    config.send_wait_timeout=3;
    httpd_handle_t server=nullptr;
    httpd_uri_t root{},join{},js{},settings{};
    root.uri="/"; root.method=HTTP_GET; root.handler=form;
    join.uri=editing ? "/settings" : "/join"; join.method=HTTP_POST; join.handler=receive;
    js.uri=VOX_STUDIO_SCRIPT_PATH; js.method=HTTP_GET; js.handler=form;
    settings.uri="/settings"; settings.method=HTTP_GET; settings.handler=form;
    bool ready=httpd_start(&server,&config)==ESP_OK;
    if (ready) ready=httpd_register_uri_handler(server,&root)==ESP_OK &&
                     httpd_register_uri_handler(server,&join)==ESP_OK;
    if (ready && editing) ready=httpd_register_uri_handler(server,&js)==ESP_OK &&
                                httpd_register_uri_handler(server,&settings)==ESP_OK;
    if (ready) {
        status("VOX:READY\n");
        const auto start=xTaskGetTickCount();
        while (!submitted.load() && xTaskGetTickCount()-start<pdMS_TO_TICKS(300000))
            vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (server) check(httpd_stop(server));
    stopRadio();
    if (!ready || !submitted.load()) {
        status(ready ? "VOX:EXPIRED\n" : "VOX:ERROR\n");
        return false;
    }
    return true;
}
}

extern "C" void app_main() {
#ifdef VOX_OTA
    vox::update::boot();
#endif
    esp_log_level_set("*",ESP_LOG_NONE);
    usb_serial_jtag_driver_config_t usb=USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    check(nvs_flash_init()); // never auto-erase an existing partition
    check(nvs_open("vox",NVS_READWRITE,&store));
    size_t size=sizeof saved;
    auto read=nvs_get_blob(store,"profile",&saved,&size);
    bool configured=read==ESP_OK && loaded(saved,size);
    if (!configured && read!=ESP_ERR_NVS_NOT_FOUND) halt();

#ifdef VOX_DISPLAY_FIRST
    // Trial deadline is already armed. Leave the strip buffer off the task
    // stack and release SPI before radio startup. Never retry a partial frame.
    static vox::C3DisplayBus bus;
    static vox::GC9A01<vox::C3DisplayBus> panel(bus);
    const bool displayOK=panel.showOnce();
#elif defined(VOX_OTA)
    constexpr bool displayOK=true;
#endif

    events=xEventGroupCreate();
    if (!events) halt();
    check(esp_netif_init());
    check(esp_event_loop_create_default());
    sta=esp_netif_create_default_wifi_sta();
    if (!esp_netif_create_default_wifi_ap() || !sta) halt();
    check(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,nullptr));
    check(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,event,nullptr));
    wifi_init_config_t wifi=WIFI_INIT_CONFIG_DEFAULT();
    wifi.nvs_enable=0;
    check(esp_wifi_init(&wifi));
    check(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    if (configured) station(saved.network);
#ifdef VOX_LAN
    if (configured) localServer.load(store);
    bool attempted=false;
#endif
    Pairing pairing;
#ifdef VOX_EYES_REVIEW
    eyesBoard.task=xTaskGetCurrentTaskHandle();
#endif
    auto last=xTaskGetTickCount();
    for (;;) {
#ifdef VOX_LAN
        const bool connected=xEventGroupGetBits(events)&online;
        if (!connected) {
            localServer.stop();
            attempted=false;
        } else if (localServer.enabled() && !attempted) {
            attempted=true;
            localServer.start(sta,form,receive);
        }
#ifdef VOX_OTA
        if (vox::update::staged) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_restart();
        }
        // A failed display trial keeps status available but cannot confirm.
        // Sample again after any server start, not from the earlier copy.
        if (displayOK) vox::update::checkHealth(observeLink,[]{ return localServer.running(); });
#ifdef VOX_EYES_REVIEW
        if (eyesBoard.stable()) eyes.prepare(activateEyes);
#endif
#endif
#endif
        char c=0;
        if (usb_serial_jtag_read_bytes(&c,1,usbWait)==1 && pairing.feed(c)) {
            if (pairing.request==Request::Status) {
                report(configured,pairing.key);
                pairing.clear();
                continue;
            }
#ifdef VOX_OTA
            if (vox::update::trial || vox::update::staged) {
                pairing.clear();
                status("VOX:ERROR\n");
                continue;
            }
#endif
            if (pairing.request==Request::PairBrowser) {
#ifdef VOX_LAN
                char pin[65]{},ip[16]{};
                if (localServer.invite(pairing.key,pin,ip)) {
                    char line[116];
                    // The suffix correlates the reply, never echo the one-time code.
                    std::snprintf(line,sizeof line,"VOX:PAIR:%.22s:%.64s:%.15s\n",pairing.key+10,pin,ip);
                    status(line);
                } else status("VOX:OFFLINE\n");
#else
                status("VOX:UNSUPPORTED\n");
#endif
                pairing.clear();
                continue;
            }
            if (pairing.request==Request::EnableLan || pairing.request==Request::DisableLan) {
#ifdef VOX_LAN
                if (pairing.request==Request::DisableLan) {
                    if (localServer.revoke(store)) {
                        char line[64];
                        std::snprintf(line,sizeof line,"VOX:DISABLED:%s\n",pairing.key);
                        status(line);
                    } else status("VOX:ERROR\n");
                } else if (!(xEventGroupGetBits(events)&online)) status("VOX:OFFLINE\n");
                else {
                    char pin[65]{};
                    attempted=true;
                    if (localServer.provision(store,pairing.key,pin,sta) &&
                        localServer.start(sta,form,receive)) {
                        char line[96];
                        std::snprintf(line,sizeof line,"VOX:SECURE:%s\n",pin);
                        status(line);
                    } else {
                        localServer.revoke(store);
                        status("VOX:ERROR\n");
                    }
                }
#else
                status("VOX:UNSUPPORTED\n");
#endif
                pairing.clear();
                continue;
            }
            if (pairing.request==Request::Studio && !configured) {
                pairing.clear();
                status("VOX:EMPTY\n");
                continue;
            }
#ifdef VOX_LAN
            // Never carry administrative access to a newly configured network.
            if (pairing.request==Request::Setup && !localServer.revoke(store)) {
                pairing.clear();
                status("VOX:ERROR\n");
                continue;
            }
            localServer.stop();
            attempted=false;
#endif
            if (configured) stopRadio();
            bool accepted=false;
            const bool submittedOk=portal(pairing);
            if (submittedOk && editing) {
                status("VOX:UPDATED\n");
            } else if (submittedOk) {
                status("VOX:TESTING\n");
                station(trial);
                bool joined=xEventGroupWaitBits(events,online,pdFALSE,pdFALSE,pdMS_TO_TICKS(20000))&online;
                accepted=accept(trial,joined,[](const Settings& network) {
                    Stored candidate{network,saved.extras};
                    bool ok=persist(candidate);
                    wipe(&candidate,sizeof candidate);
                    return ok;
                });
                if (accepted) {
                    saved.network=trial;
                    configured=true;
                    status("VOX:SAVED\n");
                } else {
                    stopRadio();
                    status(joined ? "VOX:ERROR\n" : "VOX:FAILED\n");
                }
            }
            wipe(&trial,sizeof trial);
            if (!accepted && configured) station(saved.network);
            last=xTaskGetTickCount();
        }
        if (configured && xTaskGetTickCount()-last>=pdMS_TO_TICKS(30000)) {
            last=xTaskGetTickCount();
            if (!(xEventGroupGetBits(events)&online)) esp_wifi_connect();
        }
    }
}
