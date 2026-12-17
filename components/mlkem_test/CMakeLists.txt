idf_component_register(
    SRCS "mlkem_test.c"
    INCLUDE_DIRS "."
    REQUIRES
        mlkem_native
        platform_rng
        esp_system
        esp_timer
        esp_driver_gpio
        freertos
        log
        mbedtls
)

target_link_libraries(
    ${COMPONENT_LIB}
    INTERFACE
    "-Wl,--wrap=randombytes"
)
