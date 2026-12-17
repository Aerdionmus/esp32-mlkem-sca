idf_component_register(
    SRCS "platform_rng.c"
    INCLUDE_DIRS "."
    REQUIRES
        bootloader_support
        mbedtls
)
