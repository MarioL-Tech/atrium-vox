#pragma once
#include "eyes_review.hpp"
#include "gc9a01_c3.hpp"
#include "ota.hpp"
#include "esp_random.h"
#include "esp_image_format.h"
#include "bootloader_common.h"

#if !VOX_EYES_REVIEW || VOX_DISPLAY_FIRST
#error "Only the isolated eyes review may use this adapter"
#endif

namespace vox::eyes {
static_assert(releaseNumber==1,"Review link only, never a release");

class Measurement {
    uint8_t block[2048]{};
    static const esp_partition_t* slot(unsigned index) {
        const auto* part=esp_partition_find_first(ESP_PARTITION_TYPE_APP,
            index ? ESP_PARTITION_SUBTYPE_APP_OTA_1 : ESP_PARTITION_SUBTYPE_APP_OTA_0,nullptr);
        if (!part || part->address!=(index ? 0x200000u : 0x10000u) ||
            part->size!=update::slot) return nullptr;
        return part;
    }
public:
    bool layout(Layout& out) const {
        const auto* running=esp_ota_get_running_partition();
        const auto* selected=esp_ota_get_boot_partition();
        const auto* data=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,nullptr);
        if (!running || !selected || !data || data->address!=0xd000 || data->size!=0x2000 ||
            esp_ota_get_app_partition_count()!=2) return false;
        out={};
        out.running=running->address;
        out.selected=selected->address;
        // The API can default to A or return the first matching record.
        // Require two distinct, explicit VALID slots and the real winner.
        for (unsigned i=0;i<2;++i) {
            esp_ota_select_entry_t record{};
            if (esp_partition_read(data,i*0x1000,&record,sizeof record)!=ESP_OK ||
                record.ota_state!=ESP_OTA_IMG_VALID || record.ota_seq==0 ||
                record.ota_seq==UINT32_MAX ||
                record.crc!=bootloader_common_ota_select_crc(&record)) return false;
            const unsigned index=(record.ota_seq-1)%2;
            if (out.sequence[index]) return false;
            out.sequence[index]=record.ota_seq;
            const auto* part=slot(index);
            esp_ota_img_states_t state{};
            if (!part || esp_ota_get_state_partition(part,&state)!=ESP_OK ||
                state!=ESP_OTA_IMG_VALID) return false;
        }
        return out.valid();
    }

    bool image(unsigned index,Image& out) {
        const auto* part=slot(index);
        if (!part) return false;
        const esp_partition_pos_t pos{part->address,part->size};
        esp_image_metadata_t meta{};
        meta.start_addr=pos.offset;
        if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT,&pos,&meta)!=ESP_OK ||
            meta.start_addr!=pos.offset || meta.image.hash_appended!=1 ||
            meta.image_len<update::prefixSize+32 || meta.image_len>part->size) return false;
        // Hash exactly the application bytes, INCLUDING the ESP digest trailer.
        // The partition hash alone is not the Vox manifest digest.
        out.length=meta.image_len;
        mbedtls_sha256_context sha;
        mbedtls_sha256_init(&sha);
        bool ok=mbedtls_sha256_starts(&sha,0)==0;
        for (size_t at=0;ok && at<out.length;at+=sizeof block) {
            const size_t n=std::min<size_t>(sizeof block,out.length-at);
            ok=esp_partition_read(part,at,block,n)==ESP_OK &&
               mbedtls_sha256_update(&sha,block,n)==0;
        }
        ok=ok && mbedtls_sha256_finish(&sha,out.digest.data())==0;
        mbedtls_sha256_free(&sha);
        return ok;
    }

    bool nonce(std::array<uint8_t,16>& out) const {
        esp_fill_random(out.data(),out.size());
        return true;
    }
    int64_t nowUs() const { return esp_timer_get_time(); }
    void offer(const Review& review,bool (*activate)()) const { eyes::offer(review,activate); }
    bool consume(IdleOnce& action) const { return consumeOwnerAction(action); }
};
}
