#include "mlkem_test.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"
#include "mlkem_native.h"
#include "platform_rng.h"

#include "mlkem_test_vectors.h"

#define TAG "mlkem_test"
#define MLKEM_TEST_TASK_STACK_SIZE 32768
#define MLKEM_TEST_TASK_PRIORITY 5

static volatile uint32_t rng_call_count;
static TaskHandle_t mlkem_test_task_handle;
static portMUX_TYPE mlkem_test_task_handle_mux =
    portMUX_INITIALIZER_UNLOCKED;

int __real_randombytes(uint8_t *out, size_t outlen);

static void set_mlkem_test_task_handle(TaskHandle_t handle)
{
    portENTER_CRITICAL(&mlkem_test_task_handle_mux);
    mlkem_test_task_handle = handle;
    portEXIT_CRITICAL(&mlkem_test_task_handle_mux);
}

static TaskHandle_t get_mlkem_test_task_handle(void)
{
    TaskHandle_t handle;

    portENTER_CRITICAL(&mlkem_test_task_handle_mux);
    handle = mlkem_test_task_handle;
    portEXIT_CRITICAL(&mlkem_test_task_handle_mux);

    return handle;
}

int __wrap_randombytes(uint8_t *out, size_t outlen)
{
    TaskHandle_t test_task_handle = get_mlkem_test_task_handle();

    if (test_task_handle != NULL &&
        xTaskGetCurrentTaskHandle() == test_task_handle) {
        rng_call_count++;
        return PLATFORM_RNG_ERR_NOT_INITIALIZED;
    }

    return __real_randombytes(out, outlen);
}

static void reset_rng_call_count(void)
{
    rng_call_count = 0;
}

static uint32_t get_rng_call_count(void)
{
    return rng_call_count;
}

static bool compare_vector(
    const char *test_name,
    const uint8_t *actual,
    const uint8_t *expected,
    size_t length)
{
    if (memcmp(actual, expected, length) == 0) {
        ESP_LOGI(TAG, "%s expected comparison: PASS", test_name);
        return true;
    }

    ESP_LOGE(TAG, "%s expected comparison: FAIL", test_name);
    return false;
}

static void mlkem_test_task(void *argument)
{
    uint8_t keygen_pk[MLKEM768_PUBLICKEYBYTES];
    uint8_t keygen_sk[MLKEM768_SECRETKEYBYTES];
    uint8_t keygen_coins[2 * MLKEM_SYMBYTES];
    uint8_t encap_ct[MLKEM768_CIPHERTEXTBYTES];
    uint8_t encap_ss[MLKEM_BYTES];
    uint8_t decap_ss[MLKEM_BYTES];
    uint8_t roundtrip_pk[MLKEM768_PUBLICKEYBYTES];
    uint8_t roundtrip_sk[MLKEM768_SECRETKEYBYTES];
    uint8_t roundtrip_coins[2 * MLKEM_SYMBYTES];
    uint8_t roundtrip_ct[MLKEM768_CIPHERTEXTBYTES];
    uint8_t roundtrip_encap_ss[MLKEM_BYTES];
    uint8_t roundtrip_decap_ss[MLKEM_BYTES];
    uint32_t free_heap_before_keygen;
    uint32_t free_heap_after_keygen;
    uint32_t free_heap_before_encap = 0;
    uint32_t free_heap_after_encap = 0;
    uint32_t free_heap_before_decap = 0;
    uint32_t free_heap_after_decap = 0;
    uint32_t free_heap_before_roundtrip_keygen = 0;
    uint32_t free_heap_after_roundtrip_keygen = 0;
    uint32_t free_heap_before_roundtrip_encap = 0;
    uint32_t free_heap_after_roundtrip_encap = 0;
    uint32_t free_heap_before_roundtrip_decap = 0;
    uint32_t free_heap_after_roundtrip_decap = 0;
    uint32_t minimum_free_heap;
    UBaseType_t stack_min_free_bytes;
    int64_t keygen_start_us;
    int64_t keygen_end_us;
    int64_t encap_start_us = 0;
    int64_t encap_end_us = 0;
    int64_t decap_start_us = 0;
    int64_t decap_end_us = 0;
    int64_t roundtrip_keygen_start_us = 0;
    int64_t roundtrip_keygen_end_us = 0;
    int64_t roundtrip_encap_start_us = 0;
    int64_t roundtrip_encap_end_us = 0;
    int64_t roundtrip_decap_start_us = 0;
    int64_t roundtrip_decap_end_us = 0;
    uint32_t rng_calls;
    int ret;
    bool passed = true;
    bool encap_performed = false;
    bool decap_performed = false;
    bool roundtrip_keygen_performed = false;
    bool roundtrip_encap_performed = false;
    bool roundtrip_decap_performed = false;
    bool keygen_pk_ok;
    bool keygen_sk_ok;
    bool encap_ct_ok;
    bool encap_ss_ok;

    (void)argument;

    set_mlkem_test_task_handle(xTaskGetCurrentTaskHandle());

    memcpy(keygen_coins, acvp_keygen_d, MLKEM_SYMBYTES);
    memcpy(keygen_coins + MLKEM_SYMBYTES,
           acvp_keygen_z,
           MLKEM_SYMBYTES);

    free_heap_before_keygen = esp_get_free_heap_size();
    reset_rng_call_count();
    keygen_start_us = esp_timer_get_time();
    ret = ESP32_MLKEM_NATIVE_MLKEM768_keypair_derand(
        keygen_pk, keygen_sk, keygen_coins);
    keygen_end_us = esp_timer_get_time();
    free_heap_after_keygen = esp_get_free_heap_size();
    rng_calls = get_rng_call_count();

    if (ret != 0) {
        ESP_LOGE(TAG, "ML-KEM keygen vector: FAIL, return code %d", ret);
        passed = false;
    } else {
        ESP_LOGI(TAG, "ML-KEM keygen vector: PASS, return code 0");
        keygen_pk_ok = compare_vector(
            "ML-KEM keygen public key",
            keygen_pk,
            acvp_keygen_pk,
            sizeof(acvp_keygen_pk));
        keygen_sk_ok = compare_vector(
                "ML-KEM keygen secret key",
                keygen_sk,
                acvp_keygen_sk,
                sizeof(acvp_keygen_sk));
        passed = keygen_pk_ok && keygen_sk_ok && passed;
    }

    if (rng_calls != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM keygen RNG callback count: FAIL (%" PRIu32 ")",
                 rng_calls);
        passed = false;
    } else {
        ESP_LOGI(TAG,
                 "ML-KEM keygen RNG callback count: PASS (0)");
    }

    if (!passed) {
        goto cleanup;
    }

    free_heap_before_encap = esp_get_free_heap_size();
    encap_performed = true;
    reset_rng_call_count();
    encap_start_us = esp_timer_get_time();
    ret = ESP32_MLKEM_NATIVE_MLKEM768_enc_derand(
        encap_ct,
        encap_ss,
        acvp_encap_pk,
        acvp_encap_m);
    encap_end_us = esp_timer_get_time();
    free_heap_after_encap = esp_get_free_heap_size();
    rng_calls = get_rng_call_count();

    if (ret != 0) {
        ESP_LOGE(TAG, "ML-KEM encap vector: FAIL, return code %d", ret);
        passed = false;
    } else {
        ESP_LOGI(TAG, "ML-KEM encap vector: PASS, return code 0");
        encap_ct_ok = compare_vector(
            "ML-KEM encapsulation ciphertext",
            encap_ct,
            acvp_encap_ct,
            sizeof(acvp_encap_ct));
        encap_ss_ok = compare_vector(
                "ML-KEM encapsulation shared secret",
                encap_ss,
                acvp_encap_ss,
                sizeof(acvp_encap_ss));
        passed = encap_ct_ok && encap_ss_ok && passed;
    }

    if (rng_calls != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM encap RNG callback count: FAIL (%" PRIu32 ")",
                 rng_calls);
        passed = false;
    } else {
        ESP_LOGI(TAG,
                 "ML-KEM encap RNG callback count: PASS (0)");
    }

    if (!passed) {
        goto cleanup;
    }

    free_heap_before_decap = esp_get_free_heap_size();
    decap_performed = true;
    reset_rng_call_count();
    decap_start_us = esp_timer_get_time();
    ret = ESP32_MLKEM_NATIVE_MLKEM768_dec(
        decap_ss,
        acvp_decap_ct,
        acvp_decap_sk);
    decap_end_us = esp_timer_get_time();
    free_heap_after_decap = esp_get_free_heap_size();
    rng_calls = get_rng_call_count();

    if (ret != 0) {
        ESP_LOGE(TAG, "ML-KEM decap vector: FAIL, return code %d", ret);
        passed = false;
    } else {
        ESP_LOGI(TAG, "ML-KEM decap vector: PASS, return code 0");
        passed = compare_vector(
            "ML-KEM decapsulation shared secret",
            decap_ss,
            acvp_decap_ss,
            sizeof(acvp_decap_ss)) &&
            passed;
    }

    if (rng_calls != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM decap RNG callback count: FAIL (%" PRIu32 ")",
                 rng_calls);
        passed = false;
    } else {
        ESP_LOGI(TAG,
                 "ML-KEM decap RNG callback count: PASS (0)");
    }

    if (!passed) {
        goto cleanup;
    }

    memcpy(roundtrip_coins, acvp_keygen_d, MLKEM_SYMBYTES);
    memcpy(roundtrip_coins + MLKEM_SYMBYTES,
           acvp_keygen_z,
           MLKEM_SYMBYTES);

    reset_rng_call_count();
    free_heap_before_roundtrip_keygen = esp_get_free_heap_size();
    roundtrip_keygen_performed = true;
    roundtrip_keygen_start_us = esp_timer_get_time();
    ret = ESP32_MLKEM_NATIVE_MLKEM768_keypair_derand(
        roundtrip_pk,
        roundtrip_sk,
        roundtrip_coins);
    roundtrip_keygen_end_us = esp_timer_get_time();
    free_heap_after_roundtrip_keygen = esp_get_free_heap_size();

    if (ret != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM round-trip keygen: FAIL, return code %d",
                 ret);
        passed = false;
        goto cleanup;
    }
    ESP_LOGI(TAG,
             "ML-KEM round-trip keygen: PASS, return code 0");

    free_heap_before_roundtrip_encap = esp_get_free_heap_size();
    roundtrip_encap_performed = true;
    roundtrip_encap_start_us = esp_timer_get_time();
    ret = ESP32_MLKEM_NATIVE_MLKEM768_enc_derand(
        roundtrip_ct,
        roundtrip_encap_ss,
        roundtrip_pk,
        acvp_encap_m);
    roundtrip_encap_end_us = esp_timer_get_time();
    free_heap_after_roundtrip_encap = esp_get_free_heap_size();

    if (ret != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM round-trip encap: FAIL, return code %d",
                 ret);
        passed = false;
        goto cleanup;
    }
    ESP_LOGI(TAG,
             "ML-KEM round-trip encap: PASS, return code 0");

    free_heap_before_roundtrip_decap = esp_get_free_heap_size();
    roundtrip_decap_performed = true;
    roundtrip_decap_start_us = esp_timer_get_time();
    ret = ESP32_MLKEM_NATIVE_MLKEM768_dec(
        roundtrip_decap_ss,
        roundtrip_ct,
        roundtrip_sk);
    roundtrip_decap_end_us = esp_timer_get_time();
    free_heap_after_roundtrip_decap = esp_get_free_heap_size();

    if (ret != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM round-trip decap: FAIL, return code %d",
                 ret);
        passed = false;
        goto cleanup;
    }
    ESP_LOGI(TAG,
             "ML-KEM round-trip decap: PASS, return code 0");

    rng_calls = get_rng_call_count();
    if (rng_calls != 0) {
        ESP_LOGE(TAG,
                 "ML-KEM round-trip RNG callback count: FAIL (%" PRIu32 ")",
                 rng_calls);
        passed = false;
        goto cleanup;
    } else {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip RNG callback count: PASS (0)");
    }

    if (memcmp(roundtrip_encap_ss,
               roundtrip_decap_ss,
               MLKEM_BYTES) == 0) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip shared-secret comparison: PASS");
    } else {
        ESP_LOGE(TAG,
                 "ML-KEM round-trip shared-secret comparison: FAIL");
        passed = false;
    }

cleanup:
    minimum_free_heap = esp_get_minimum_free_heap_size();
    stack_min_free_bytes = uxTaskGetStackHighWaterMark(NULL);

    ESP_LOGI(TAG,
             "ML-KEM keygen free heap before: %" PRIu32 " bytes",
             free_heap_before_keygen);
    ESP_LOGI(TAG,
             "ML-KEM keygen free heap after: %" PRIu32 " bytes",
             free_heap_after_keygen);
    if (encap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM encap free heap before: %" PRIu32 " bytes",
                 free_heap_before_encap);
        ESP_LOGI(TAG,
                 "ML-KEM encap free heap after: %" PRIu32 " bytes",
                 free_heap_after_encap);
    }
    if (decap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM decap free heap before: %" PRIu32 " bytes",
                 free_heap_before_decap);
        ESP_LOGI(TAG,
                 "ML-KEM decap free heap after: %" PRIu32 " bytes",
                 free_heap_after_decap);
    }
    if (roundtrip_keygen_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip keygen free heap before: %" PRIu32 " bytes",
                 free_heap_before_roundtrip_keygen);
        ESP_LOGI(TAG,
                 "ML-KEM round-trip keygen free heap after: %" PRIu32 " bytes",
                 free_heap_after_roundtrip_keygen);
    }
    if (roundtrip_encap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip encap free heap before: %" PRIu32 " bytes",
                 free_heap_before_roundtrip_encap);
        ESP_LOGI(TAG,
                 "ML-KEM round-trip encap free heap after: %" PRIu32 " bytes",
                 free_heap_after_roundtrip_encap);
    }
    if (roundtrip_decap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip decap free heap before: %" PRIu32 " bytes",
                 free_heap_before_roundtrip_decap);
        ESP_LOGI(TAG,
                 "ML-KEM round-trip decap free heap after: %" PRIu32 " bytes",
                 free_heap_after_roundtrip_decap);
    }
    ESP_LOGI(TAG,
             "ML-KEM minimum free heap: %" PRIu32 " bytes",
             minimum_free_heap);
    ESP_LOGI(TAG,
             "ML-KEM task stack size: %d bytes",
             MLKEM_TEST_TASK_STACK_SIZE);
    ESP_LOGI(TAG,
             "ML-KEM task minimum free stack: %" PRIu32 " bytes",
             (uint32_t)stack_min_free_bytes);

    ESP_LOGI(TAG,
             "ML-KEM keygen execution time: %" PRId64 " us",
             keygen_end_us - keygen_start_us);
    if (encap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM encap execution time: %" PRId64 " us",
                 encap_end_us - encap_start_us);
    }
    if (decap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM decap execution time: %" PRId64 " us",
                 decap_end_us - decap_start_us);
    }
    if (roundtrip_keygen_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip keygen execution time: %" PRId64 " us",
                 roundtrip_keygen_end_us - roundtrip_keygen_start_us);
    }
    if (roundtrip_encap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip encap execution time: %" PRId64 " us",
                 roundtrip_encap_end_us - roundtrip_encap_start_us);
    }
    if (roundtrip_decap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM round-trip decap execution time: %" PRId64 " us",
                 roundtrip_decap_end_us - roundtrip_decap_start_us);
    }

    if (passed) {
        ESP_LOGI(TAG, "ML-KEM deterministic validation: PASS");
    } else {
        ESP_LOGE(TAG, "ML-KEM deterministic validation: FAIL");
    }

    set_mlkem_test_task_handle(NULL);
    vTaskDelete(NULL);
}

int mlkem_test_start(void)
{
    BaseType_t result = xTaskCreate(
        mlkem_test_task,
        "mlkem_test",
        MLKEM_TEST_TASK_STACK_SIZE,
        NULL,
        MLKEM_TEST_TASK_PRIORITY,
        NULL);

    return result == pdPASS ? 0 : -1;
}
