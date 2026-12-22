#pragma once
#include "lan.hpp"
#include "esp_https_server.h"
#include "esp_random.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "nvs.h"

namespace vox::setup::lan {
class Server {
    Identity id{};
    httpd_handle_t server=nullptr;
    esp_netif_t* station=nullptr;
    bool announced=false;
    static int random(void*,unsigned char* out,size_t n) {
        esp_fill_random(out,n);
        return 0;
    }
    bool peer(httpd_req_t* req) const {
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
        return localPeer(ntohl(info.ip.addr),ntohl(info.netmask.addr),ntohl(ip));
    }
public:
    bool enabled() const { return id.valid(); }
    bool running() const { return server!=nullptr; }
    void load(nvs_handle_t store) {
        size_t size=sizeof id;
        if (nvs_get_blob(store,"lan",&id,&size)!=ESP_OK || size!=sizeof id || !id.valid()) id.clear();
    }
    void stop() {
        if (announced) { mdns_free(); announced=false; }
        if (server) {
            ESP_ERROR_CHECK(httpd_ssl_stop(server));
            server=nullptr;
        }
        station=nullptr;
    }
    bool revoke(nvs_handle_t store) {
        stop();
        id.clear();
        auto result=nvs_erase_key(store,"lan");
        return (result==ESP_OK || result==ESP_ERR_NVS_NOT_FOUND) && nvs_commit(store)==ESP_OK;
    }
    bool provision(nvs_handle_t store,View token,char (&pin)[65]) {
        if (!revoke(store)) return false;
        if (issue(id,token,random,nullptr) && fingerprint(id,pin) &&
            nvs_set_blob(store,"lan",&id,sizeof id)==ESP_OK && nvs_commit(store)==ESP_OK)
            return true;
        revoke(store);
        return false;
    }
    bool permitted(httpd_req_t* req,bool write) const {
        char authority[32]{},source[64]{};
        if (!peer(req) || httpd_req_get_hdr_value_str(req,"Host",authority,sizeof authority)!=ESP_OK)
            return false;
        auto found=httpd_req_get_hdr_value_str(req,"Origin",source,sizeof source);
        if (found!=ESP_OK && found!=ESP_ERR_NOT_FOUND) return false;
        return requestAllowed(authority,source,write);
    }
    bool authenticated(httpd_req_t* req) const {
        char auth[48]{};
        bool ok=httpd_req_get_hdr_value_str(req,"Authorization",auth,sizeof auth)==ESP_OK &&
                authorized(id,auth);
        wipe(auth,sizeof auth);
        return ok;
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
        if (add("/",false) && add("/studio.js",false) &&
#ifdef VOX_OTA
            add("/firmware",false) && add("/firmware",true) &&
#endif
            add("/settings",false) && add("/settings",true) && mdns_init()==ESP_OK) {
            announced=true;
            if (mdns_hostname_set("vox")==ESP_OK) return true;
        }
        stop();
        return false;
    }
};
}
