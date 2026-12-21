#include "probe.hpp"
#include "sdkconfig.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstdio>

#if !CONFIG_IDF_TARGET_ESP32C3 || !CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG || !CONFIG_ESPTOOLPY_FLASHSIZE_4MB
#error "Vox probe requires ESP32-C3, native USB Serial/JTAG and 4 MiB flash"
#endif

extern "C" void app_main() {
    // All buffers including the strip scratch space have static storage.
    static vox::Probe probe;
    esp_chip_info_t chip{};
    esp_chip_info(&chip);
    uint32_t flash=0;
    const bool flashRead=esp_flash_get_size(nullptr,&flash)==ESP_OK;
    const auto* running=esp_ota_get_running_partition();
    const auto* other=esp_ota_get_next_update_partition(nullptr);
    const bool layout=flashRead && flash==0x400000 && running && other &&
        running->size==0x1f0000 && other->size==running->size &&
        running->address!=other->address;
    const bool passed=probe.run();
    // Repeat the report so attaching USB after boot cannot miss the result.
    for (;;) {
        std::printf("Vox probe | C3 revision %u.%u | reset %d | USB only\n",
                    unsigned(chip.revision/100),unsigned(chip.revision%100),int(esp_reset_reason()));
        std::printf("flash_configured=%u slot_bytes=%u layout=%s synthetic=%s pixels=%08x\n",
                    unsigned(flash),running ? unsigned(running->size) : 0u,
                    layout ? "OK" : "FAIL",passed ? "PASS" : "FAIL",unsigned(probe.checksum));
        std::printf("probe_bytes=%u free_8bit=%u min_free_8bit=%u largest_dma=%u stack_min_free=%u\n",
                    unsigned(sizeof(probe)),unsigned(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
                    unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT)),
                    unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)),
                    unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        std::fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
