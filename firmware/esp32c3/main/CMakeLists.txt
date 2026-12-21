idf_component_register(SRCS "main.cpp"
                       PRIV_REQUIRES app_update esp_system esp_hw_support heap spi_flash freertos)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
