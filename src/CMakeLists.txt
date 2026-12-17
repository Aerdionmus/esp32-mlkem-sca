# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

idf_component_register(
    SRCS ${app_sources}
    REQUIRES
        mlkem_native
        mlkem_test
        platform_rng
        esp_driver_gpio
        esp_hw_support
        esp_system
        esp_timer
        freertos
        log
        spi_flash
)
