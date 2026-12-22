if("$ENV{VOX_ONBOARD}" STREQUAL "1")
    idf_component_register(SRCS "onboard.cpp" EMBED_TXTFILES "setup.html" "studio.html" "studio.js"
        PRIV_REQUIRES esp_driver_usb_serial_jtag esp_event esp_http_server
                      esp_netif esp_wifi freertos heap nvs_flash)
else()
    idf_component_register(SRCS "main.cpp"
                           PRIV_REQUIRES app_update esp_system esp_hw_support heap spi_flash freertos)
endif()
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
