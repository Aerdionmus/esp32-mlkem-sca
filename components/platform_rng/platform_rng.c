#include "platform_rng.h"

#include <stddef.h>
#include <stdint.h>

#include "bootloader_random.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"

#define TAG "platform_rng"
#define PLATFORM_RNG_RESEED_INTERVAL 10000

typedef enum {
    PLATFORM_RNG_STATE_UNINITIALIZED,
    PLATFORM_RNG_STATE_INITIALIZING,
    PLATFORM_RNG_STATE_INITIALIZED,
    PLATFORM_RNG_STATE_DEINITIALIZING,
} platform_rng_state_t;

static const unsigned char personalization_string[] =
    "ESP32 ML-KEM-768 platform RNG v1";

static mbedtls_entropy_context entropy_context;
static mbedtls_ctr_drbg_context ctr_drbg_context;
static platform_rng_state_t state = PLATFORM_RNG_STATE_UNINITIALIZED;
static TaskHandle_t owner_task_handle;
static portMUX_TYPE lifecycle_mux = portMUX_INITIALIZER_UNLOCKED;

int platform_rng_init(void)
{
    TaskHandle_t current_task_handle = xTaskGetCurrentTaskHandle();
    int ret;

    portENTER_CRITICAL(&lifecycle_mux);
    if (state != PLATFORM_RNG_STATE_UNINITIALIZED) {
        portEXIT_CRITICAL(&lifecycle_mux);
        return PLATFORM_RNG_ERR_ALREADY_INITIALIZED;
    }
    state = PLATFORM_RNG_STATE_INITIALIZING;
    portEXIT_CRITICAL(&lifecycle_mux);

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

        portENTER_CRITICAL(&lifecycle_mux);
        state = PLATFORM_RNG_STATE_UNINITIALIZED;
        owner_task_handle = NULL;
        portEXIT_CRITICAL(&lifecycle_mux);

        return ret;
    }

    mbedtls_ctr_drbg_set_prediction_resistance(
        &ctr_drbg_context, MBEDTLS_CTR_DRBG_PR_OFF);
    mbedtls_ctr_drbg_set_reseed_interval(
        &ctr_drbg_context, PLATFORM_RNG_RESEED_INTERVAL);

    portENTER_CRITICAL(&lifecycle_mux);
    owner_task_handle = current_task_handle;
    state = PLATFORM_RNG_STATE_INITIALIZED;
    portEXIT_CRITICAL(&lifecycle_mux);

    return 0;
}

int platform_rng_get_bytes(uint8_t *output, size_t length)
{
    TaskHandle_t current_task_handle = xTaskGetCurrentTaskHandle();
    platform_rng_state_t current_state;
    TaskHandle_t current_owner;
    int ret;

    portENTER_CRITICAL(&lifecycle_mux);
    current_state = state;
    current_owner = owner_task_handle;
    portEXIT_CRITICAL(&lifecycle_mux);

    if (current_state != PLATFORM_RNG_STATE_INITIALIZED) {
        return PLATFORM_RNG_ERR_NOT_INITIALIZED;
    }

    if (current_task_handle != current_owner) {
        ESP_LOGE(TAG,
                 "RNG request rejected from non-owner task");
        return PLATFORM_RNG_ERR_NOT_OWNER;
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
    TaskHandle_t current_task_handle = xTaskGetCurrentTaskHandle();

    portENTER_CRITICAL(&lifecycle_mux);
    if (state == PLATFORM_RNG_STATE_UNINITIALIZED) {
        portEXIT_CRITICAL(&lifecycle_mux);
        return;
    }

    if (state != PLATFORM_RNG_STATE_INITIALIZED) {
        portEXIT_CRITICAL(&lifecycle_mux);
        ESP_LOGW(TAG,
                 "RNG deinitialization rejected while lifecycle is busy");
        return;
    }

    if (current_task_handle != owner_task_handle) {
        portEXIT_CRITICAL(&lifecycle_mux);
        ESP_LOGE(TAG,
                 "RNG deinitialization rejected from non-owner task");
        return;
    }

    state = PLATFORM_RNG_STATE_DEINITIALIZING;
    portEXIT_CRITICAL(&lifecycle_mux);

    mbedtls_ctr_drbg_free(&ctr_drbg_context);
    mbedtls_entropy_free(&entropy_context);

    portENTER_CRITICAL(&lifecycle_mux);
    owner_task_handle = NULL;
    state = PLATFORM_RNG_STATE_UNINITIALIZED;
    portEXIT_CRITICAL(&lifecycle_mux);
}

int randombytes(uint8_t *out, size_t outlen)
{
    return platform_rng_get_bytes(out, outlen);
}
