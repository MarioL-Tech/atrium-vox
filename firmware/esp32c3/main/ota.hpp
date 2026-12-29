#pragma once
#include "update.hpp"
#ifdef VOX_RECOVERY_REVIEW
#if !VOX_LAN || !VOX_OTA || defined(VOX_DISPLAY_FIRST) || defined(VOX_EYES_REVIEW)
#error "Recovery review is management-only, without display support"
#endif
// Deliberately not a key. The unchanged verifier cannot accept an update.
inline constexpr unsigned char releaseKey[]={0};
inline constexpr unsigned releaseNumber=1;
#else
#include "release_key.hpp"
#endif
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_http_server.h"
#include <atomic>

#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "OTA requires the rollback-capable ESP-IDF bootloader"
#endif

namespace vox::update {
struct PartitionWriter {
    esp_ota_handle_t handle{};
    const esp_partition_t* target=nullptr;
    bool begin(size_t length) {
        const auto* active=esp_ota_get_running_partition();
        const auto* boot=esp_ota_get_boot_partition();
        target=esp_ota_get_next_update_partition(nullptr);
#ifdef VOX_RECOVERY_REVIEW
        // Never treat B as the recovery application, even in a host double.
        if (!active || active->address!=0x10000) return false;
#endif
        // Never erase the fallback if the current baseline is not confirmed.
        esp_ota_img_states_t state{};
        if (!active || !boot || !target || boot->address!=active->address ||
            esp_ota_get_state_partition(active,&state)!=ESP_OK || state!=ESP_OTA_IMG_VALID ||
            active->size!=slot || target->size!=slot ||
            !((active->address==0x10000 && target->address==0x200000) ||
              (active->address==0x200000 && target->address==0x10000))) return false;
        return esp_ota_begin(target,length,&handle)==ESP_OK;
    }
    bool write(const Byte* block,size_t length) { return esp_ota_write(handle,block,length)==ESP_OK; }
    void abort() { esp_ota_abort(handle); }
    bool finish() { return esp_ota_end(handle)==ESP_OK; }
    bool select() { return esp_ota_set_boot_partition(target)==ESP_OK; }
};

inline std::atomic<bool> trial{false},staged{false};
inline esp_timer_handle_t deadline=nullptr;
inline Health health;
#ifdef VOX_RECOVERY_REVIEW
// Written only by the single boot check, before starting either server.
// Read success is not a VALID assertion or a reason to clear trial.
inline std::atomic<bool> initialStateReadable{false};
#endif

// Arm before NVS or network setup. A reset of an unconfirmed trial causes
// the rollback-enabled bootloader to choose the previous valid application.
inline void boot() {
    esp_ota_img_states_t state{};
    const auto* running=esp_ota_get_running_partition();
#ifdef VOX_RECOVERY_REVIEW
    const auto result=esp_ota_get_state_partition(running,&state);
    initialStateReadable=result==ESP_OK;
    if (result!=ESP_OK ||
#else
    if (esp_ota_get_state_partition(running,&state)!=ESP_OK ||
#endif
        state!=ESP_OTA_IMG_PENDING_VERIFY) return;
    trial=true;
    esp_timer_create_args_t timer{};
    timer.callback=[](void*) { if (trial.load()) esp_restart(); };
    timer.name="vox-trial";
    if (esp_timer_create(&timer,&deadline)!=ESP_OK ||
        esp_timer_start_once(deadline,90000000)!=ESP_OK) esp_restart();
}

template<class Observe,class Running>
inline void checkHealth(Observe observe,Running running) {
    if (!trial || !health.ready(observe,running,[]{ return esp_timer_get_time(); })) return;
    if (esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK) esp_restart();
    trial=false;
    esp_timer_stop(deadline);
    esp_timer_delete(deadline);
}

inline Result upload(httpd_req_t* req) {
    const auto start=esp_timer_get_time();
    auto read=[&](Byte* out,size_t count) {
        while (count) {
            if (esp_timer_get_time()-start>120000000) return false;
            int n=httpd_req_recv(req,reinterpret_cast<char*>(out),count);
            if (n<=0) return false;
            out+=n;
            count-=size_t(n);
        }
        return true;
    };
    PartitionWriter flash;
    return install(req->content_len,releaseNumber,releaseKey,sizeof releaseKey,read,flash);
}
}
