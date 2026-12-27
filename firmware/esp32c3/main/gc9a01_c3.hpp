#pragma once
// Seven-pin GC9A01 variant only. No backlight or audio pins.
#include "gc9a01.hpp"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if (VOX_DISPLAY_FIRST + VOX_EYES_REVIEW != 1) || !VOX_OTA || !VOX_LAN || !CONFIG_IDF_TARGET_ESP32C3 || \
    !CONFIG_ESP_CONSOLE_NONE || !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "Display requires the silent rollback-capable C3 OTA target"
#endif

namespace vox {
class C3DisplayBus {
    static constexpr auto cs=GPIO_NUM_10, dc=GPIO_NUM_21, rst=GPIO_NUM_5;
    spi_device_handle_t device=nullptr;

    static bool outputHigh(gpio_num_t pin) {
        gpio_config_t cfg{};
        cfg.pin_bit_mask=1ULL<<pin;
        cfg.mode=GPIO_MODE_OUTPUT;
        return gpio_set_level(pin,1)==ESP_OK && gpio_config(&cfg)==ESP_OK;
    }
public:
    bool open() {
        // Dedicated SPI2, manual CS held across D/C changes and FIFO chunks.
        if (!outputHigh(cs) || !outputHigh(rst) || !outputHigh(dc)) return false;
        spi_bus_config_t bus{};
        bus.sclk_io_num=GPIO_NUM_6;
        bus.mosi_io_num=GPIO_NUM_7;
        bus.miso_io_num=bus.quadwp_io_num=bus.quadhd_io_num=-1;
        bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;
        bus.max_transfer_sz=64;
        if (spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_DISABLED)!=ESP_OK) return false;
        spi_device_interface_config_t config{};
        config.clock_speed_hz=4000000;
        config.mode=0;
        config.spics_io_num=-1;
        config.queue_size=1;
        if (spi_bus_add_device(SPI2_HOST,&config,&device)==ESP_OK) return true;
        spi_bus_free(SPI2_HOST);
        return false;
    }
    bool select(bool active) { return gpio_set_level(cs,!active)==ESP_OK; }
    bool data(bool active) { return gpio_set_level(dc,active)==ESP_OK; }
    bool reset(bool active) { return gpio_set_level(rst,!active)==ESP_OK; }
    void delayMs(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)+1); }
    bool write(const uint8_t* bytes,size_t size) {
        if (!bytes || !size || size>64) return false;
        spi_transaction_t t{};
        t.length=size*8;
        // IDF 5.5.7 C3 spi_ll_write_buffer reads whole 32-bit words even
        // for an 8-bit command. Pad storage, never the number of wire bits.
        alignas(uint32_t) uint8_t padded[12];
        if (size<=sizeof t.tx_data) {
            t.flags=SPI_TRANS_USE_TXDATA;
            std::memset(t.tx_data,0,sizeof t.tx_data);
            std::memcpy(t.tx_data,bytes,size);
        } else if (size%4) {
            // Reference parameters include six-, seven- and ten-byte
            // bursts. Keep the final word accessible until polling ends.
            if (size>sizeof padded) return false;
            std::memset(padded,0,sizeof padded);
            std::memcpy(padded,bytes,size);
            t.tx_buffer=padded;
        } else {
            t.tx_buffer=bytes;
        }
        return spi_device_polling_transmit(device,&t)==ESP_OK;
    }
    bool close() {
        const bool deselected=select(false);
        const bool released=reset(false);
        return spi_bus_remove_device(device)==ESP_OK &&
               spi_bus_free(SPI2_HOST)==ESP_OK && deselected && released;
    }
};
}
