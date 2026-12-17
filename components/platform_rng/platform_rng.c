#include "platform_rng.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bootloader_random.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"

#define PLATFORM_RNG_RESEED_INTERVAL 10000

static const unsigned char personalization_string[] =
    "ESP32 ML-KEM-768 platform RNG v1";

static mbedtls_entropy_context entropy_context;
static mbedtls_ctr_drbg_context ctr_drbg_context;
static bool initialized;

int platform_rng_init(void)
{
    int ret;

    if (initialized) {
        return PLATFORM_RNG_ERR_ALREADY_INITIALIZED;
    }

    mbedtls_entropy_init(&entropy_context);
    mbedtls_ctr_drbg_init(&ctr_drbg_context);

    bootloader_random_enable();
    ret = mbedtls_ctr_drbg_seed(
        &ctr_drbg_context,
        mbedtls_entropy_func,
        &entropy_context,
        personalization_string,
        sizeof(personalization_string) - 1);
    bootloader_random_disable();

    if (ret != 0) {
        mbedtls_ctr_drbg_free(&ctr_drbg_context);
        mbedtls_entropy_free(&entropy_context);
        initialized = false;
        return ret;
    }

    mbedtls_ctr_drbg_set_prediction_resistance(
        &ctr_drbg_context, MBEDTLS_CTR_DRBG_PR_OFF);
    mbedtls_ctr_drbg_set_reseed_interval(
        &ctr_drbg_context, PLATFORM_RNG_RESEED_INTERVAL);

    initialized = true;
    return 0;
}

int platform_rng_get_bytes(uint8_t *output, size_t length)
{
    int ret;

    if (!initialized) {
        return PLATFORM_RNG_ERR_NOT_INITIALIZED;
    }

    if (output == NULL) {
        return PLATFORM_RNG_ERR_INVALID_ARGUMENT;
    }

    if (length == 0) {
        return 0;
    }

    if (length > MBEDTLS_CTR_DRBG_MAX_REQUEST) {
        return MBEDTLS_ERR_CTR_DRBG_REQUEST_TOO_BIG;
    }

    bootloader_random_enable();
    ret = mbedtls_ctr_drbg_random(
        &ctr_drbg_context, output, length);
    bootloader_random_disable();

    return ret;
}

void platform_rng_deinit(void)
{
    if (!initialized) {
        return;
    }

    initialized = false;
    mbedtls_ctr_drbg_free(&ctr_drbg_context);
    mbedtls_entropy_free(&entropy_context);
}

int randombytes(uint8_t *out, size_t outlen)
{
    return platform_rng_get_bytes(out, outlen);
}
