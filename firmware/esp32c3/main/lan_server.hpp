#pragma once
#include "browsers.hpp"
#include "studio_assets.hpp"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include <cstdio>
#include "esp_https_server.h"
#include "esp_random.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "nvs.h"

namespace vox::setup::lan {
class Server {
    Identity id{};
    Browsers browsers{};
    Invitation invitation{};
    portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
    bool save(nvs_handle_t store,const Browsers& candidate) {
        if (nvs_set_blob(store,"browsers",&candidate,sizeof candidate)!=ESP_OK ||
            nvs_commit(store)!=ESP_OK) return false;
        browsers=candidate;
        return true;
    }
    httpd_handle_t server=nullptr;
    esp_netif_t* station=nullptr;
    bool announced=false;
    static int random(void*,unsigned char* out,size_t n) {
        esp_fill_random(out,n);
        return 0;
    }
    bool peer(httpd_req_t* req,uint32_t& board) const {
        sockaddr_storage addr{};
        socklen_t len=sizeof addr;
        esp_netif_ip_info_t info{};
        if (!station || esp_netif_get_ip_info(station,&info)!=ESP_OK ||
            getpeername(httpd_req_to_sockfd(req),reinterpret_cast<sockaddr*>(&addr),&len)) return false;
        uint32_t ip=0;
        if (addr.ss_family==AF_INET) {
            ip=reinterpret_cast<sockaddr_in*>(&addr)->sin_addr.s_addr;
        }
#if CONFIG_LWIP_IPV6
        else if (addr.ss_family==AF_INET6) {
            const auto& v6=reinterpret_cast<sockaddr_in6*>(&addr)->sin6_addr;
            if (!IN6_IS_ADDR_V4MAPPED(&v6)) return false;
            std::memcpy(&ip,v6.s6_addr+12,sizeof ip);
        }
#endif
        board=ntohl(info.ip.addr);
        return localPeer(board,ntohl(info.netmask.addr),ntohl(ip));
    }
public:
    bool enabled() const { return id.valid(); }
    bool running() const { return server!=nullptr; }
    void load(nvs_handle_t store) {
        size_t size=sizeof id;
        if (nvs_get_blob(store,"lan",&id,&size)!=ESP_OK || size!=sizeof id || !id.valid()) id.clear();
        size=sizeof browsers;
        if (nvs_get_blob(store,"browsers",&browsers,&size)!=ESP_OK ||
            size!=sizeof browsers || !browsers.matches(id)) browsers={};
    }
    void stop() {
        if (announced) { mdns_free(); announced=false; }
        if (server) {
            ESP_ERROR_CHECK(httpd_ssl_stop(server));
            server=nullptr;
        }
        station=nullptr;
        invitation.clear();
    }
    bool revoke(nvs_handle_t store) {
        stop();
        id.clear();
        browsers={};
        auto removed=nvs_erase_key(store,"browsers");
        auto result=nvs_erase_key(store,"lan");
        return (result==ESP_OK || result==ESP_ERR_NVS_NOT_FOUND) && nvs_commit(store)==ESP_OK &&
               (removed==ESP_OK || removed==ESP_ERR_NVS_NOT_FOUND);
    }
    bool provision(nvs_handle_t store,View token,char (&pin)[65],esp_netif_t* net) {
        esp_netif_ip_info_t info{};
        if (esp_netif_get_ip_info(net,&info)!=ESP_OK || !privateAddress(ntohl(info.ip.addr))) return false;
        if (!revoke(store)) return false;
        if (issue(id,token,random,nullptr,ntohl(info.ip.addr)) && fingerprint(id,pin) &&
            nvs_set_blob(store,"lan",&id,sizeof id)==ESP_OK && nvs_commit(store)==ESP_OK)
            return true;
        revoke(store);
        return false;
    }
    bool permitted(httpd_req_t* req,bool write) const {
        char authority[32]{},source[64]{};
        uint32_t board=0;
        if (!peer(req,board) || httpd_req_get_hdr_value_str(req,"Host",authority,sizeof authority)!=ESP_OK)
            return false;
        auto found=httpd_req_get_hdr_value_str(req,"Origin",source,sizeof source);
        if (found!=ESP_OK && found!=ESP_ERR_NOT_FOUND) return false;
        return requestAllowed(authority,source,write,board);
    }
    bool authenticated(httpd_req_t* req) const {
        char cookies[384]{},client[12]{};
        bool ok=httpd_req_get_hdr_value_str(req,"X-Vox-Client",client,sizeof client)==ESP_OK &&
                View(client)=="Studio" &&
                httpd_req_get_hdr_value_str(req,"Cookie",cookies,sizeof cookies)==ESP_OK &&
                browsers.matches(id) && browsers.find(cookies)>=0;
        wipe(cookies,sizeof cookies);
        return ok;
    }
    bool invite(View randomCode,char (&pin)[65],char (&ip)[16]) {
        esp_netif_ip_info_t info{};
        if (!running() || !fingerprint(id,pin) ||
            esp_netif_get_ip_info(station,&info)!=ESP_OK || !privateAddress(ntohl(info.ip.addr))) return false;
        formatIp(ntohl(info.ip.addr),ip);
        auto now=esp_timer_get_time();
        portENTER_CRITICAL(&guard);
        invitation.arm(randomCode,now);
        portEXIT_CRITICAL(&guard);
        return true;
    }
    // Called only on the HTTPS service thread after host, subnet and origin checks.
    esp_err_t session(httpd_req_t* req,nvs_handle_t store) {
        char input[16]{},cookies[384]{};
        Browsers candidate=browsers;
        if (req->content_len || httpd_req_get_hdr_value_str(req,"X-Vox-Pair",input,sizeof input)!=ESP_OK)
            return ESP_FAIL;
        httpd_resp_set_hdr(req,"Cache-Control","no-store");
        if (View(input)=="invite") {
            if (!authenticated(req)) {
                httpd_resp_set_status(req,"401 Unauthorized");
                return httpd_resp_sendstr(req,"Pair this browser first.");
            }
            char token[33]{},pin[65]{},ip[16]{},body[144]{};
            unsigned char bytes[16];
            esp_fill_random(bytes,sizeof bytes);
            randomHex(bytes,token);
            wipe(bytes,sizeof bytes);
            bool ready=invite(token,pin,ip);
            if (ready) std::snprintf(body,sizeof body,
                "{\"code\":\"%.10s\",\"ip\":\"%.15s\",\"pin\":\"%.64s\"}",token,ip,pin);
            wipe(token,sizeof token);
            if (!ready) return ESP_FAIL;
            httpd_resp_set_type(req,"application/json");
            auto sent=httpd_resp_sendstr(req,body);
            wipe(body,sizeof body);
            return sent;
        }
        if (View(input)=="forget") {
            bool removed=httpd_req_get_hdr_value_str(req,"Cookie",cookies,sizeof cookies)==ESP_OK &&
                         candidate.remove(cookies);
            wipe(cookies,sizeof cookies);
            if (removed && !save(store,candidate)) return ESP_FAIL;
            if (removed) {
                portENTER_CRITICAL(&guard);
                invitation.clear();
                portEXIT_CRITICAL(&guard);
            }
            httpd_resp_set_hdr(req,"Set-Cookie","__Host-vox=; Secure; HttpOnly; SameSite=Strict; Path=/; Max-Age=0");
            return httpd_resp_sendstr(req,"Locked");
        }
        auto now=esp_timer_get_time();
        portENTER_CRITICAL(&guard);
        bool accepted=invitation.redeem(input,now);
        portEXIT_CRITICAL(&guard);
        wipe(input,sizeof input);
        if (!accepted) {
            httpd_resp_set_status(req,"403 Forbidden");
            return httpd_resp_sendstr(req,"Invalid or expired code");
        }
        unsigned char bytes[16];
        esp_fill_random(bytes,sizeof bytes);
        char token[33]{};
        randomHex(bytes,token);
        wipe(bytes,sizeof bytes);
        bool ok=candidate.add(id,token) && save(store,candidate);
        if (ok) std::snprintf(cookies,sizeof cookies,
            "__Host-vox=%s; Secure; HttpOnly; SameSite=Strict; Path=/; Max-Age=2592000",token);
        wipe(token,sizeof token);
        if (!ok) return ESP_FAIL;
        httpd_resp_set_hdr(req,"Set-Cookie",cookies);
        auto sent=httpd_resp_sendstr(req,"Paired");
        wipe(cookies,sizeof cookies);
        return sent;
    }
    using Handler=esp_err_t (*)(httpd_req_t*);
    bool start(esp_netif_t* net,Handler get,Handler post) {
        if (running()) return true;
        esp_netif_ip_info_t info{};
        if (!enabled() || esp_netif_get_ip_info(net,&info)!=ESP_OK ||
            !privateAddress(ntohl(info.ip.addr)) || !info.netmask.addr) return false;
        station=net;
        httpd_ssl_config_t cfg=HTTPD_SSL_CONFIG_DEFAULT();
        cfg.transport_mode=HTTPD_SSL_TRANSPORT_SECURE;
        cfg.port_secure=443;
        cfg.httpd.stack_size=12288;
        cfg.httpd.max_open_sockets=2;
        cfg.httpd.lru_purge_enable=true;
        cfg.httpd.recv_wait_timeout=4;
        cfg.httpd.send_wait_timeout=4;
        cfg.servercert=id.cert;
        cfg.servercert_len=id.certSize;
        cfg.prvtkey_pem=id.key;
        cfg.prvtkey_len=id.keySize;
        httpd_handle_t handle=nullptr;
        if (httpd_ssl_start(&handle,&cfg)!=ESP_OK) return false;
        server=handle;
        auto add=[&](const char* path,bool write) {
            httpd_uri_t uri{};
            uri.uri=path;
            uri.method=write ? HTTP_POST : HTTP_GET;
            uri.handler=write ? post : get;
            uri.user_ctx=this;
            return httpd_register_uri_handler(server,&uri)==ESP_OK;
        };
        if (add("/",false) && add(VOX_STUDIO_SCRIPT_PATH,false) &&
            add("/session",true) && add("/diagnostics",false) &&
#ifdef VOX_OTA
            add("/firmware",false) && add("/firmware",true) &&
#endif
            add("/settings",false) && add("/settings",true)) {
            if (mdns_init()==ESP_OK) {
                announced=mdns_hostname_set("vox")==ESP_OK;
                if (!announced) mdns_free();
            }
            return true;
        }
        stop();
        return false;
    }
};
}
