#include "mlkem_test.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_idf_version.h"
#include "esp_private/esp_clk.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"
#include "mbedtls/platform_util.h"
#include "mlkem_native.h"
#include "platform_rng.h"

#include "mlkem_test_vectors.h"

#define TAG "mlkem_test"
#define MLKEM_TEST_TASK_STACK_SIZE 32768
#define MLKEM_TEST_TASK_PRIORITY 5
#define RANDOMIZED_KEYGEN_EXPECTED_CALLBACKS 2U
#define RANDOMIZED_KEYGEN_EXPECTED_REQUESTED_BYTES 128U
#define RANDOMIZED_KEYGEN_EXPECTED_SUCCESS_CALLBACKS 2U
#define RANDOMIZED_KEYGEN_EXPECTED_FAILURE_CALLBACKS 0U
#define RANDOMIZED_ENCAP_EXPECTED_CALLBACKS 1U
#define RANDOMIZED_ENCAP_EXPECTED_REQUESTED_BYTES MLKEM_SYMBYTES
#define RANDOMIZED_ENCAP_EXPECTED_SUCCESS_CALLBACKS 1U
#define RANDOMIZED_ENCAP_EXPECTED_FAILURE_CALLBACKS 0U
#define RANDOMIZED_KEM_INTEGRATION_EXPECTED_CALLBACKS 2U
#define RANDOMIZED_KEM_INTEGRATION_EXPECTED_REQUESTED_BYTES 96U
#define RANDOMIZED_KEM_INTEGRATION_EXPECTED_SUCCESS_CALLBACKS 2U
#define RANDOMIZED_KEM_INTEGRATION_EXPECTED_FAILURE_CALLBACKS 0U
#ifndef SCA_MEASUREMENT_MODE
#define SCA_MEASUREMENT_MODE 0
#endif
#ifndef SCA_WARMUP_COUNT
#define SCA_WARMUP_COUNT 1U
#endif
#if SCA_WARMUP_COUNT < 0
#error "SCA_WARMUP_COUNT must not be negative"
#endif
#ifndef SCA_TRACE_COUNT
#define SCA_TRACE_COUNT 10U
#endif
#if SCA_TRACE_COUNT < 1
#error "SCA_TRACE_COUNT must be at least 1"
#endif
#ifndef SCA_ARM_DELAY_MS
#define SCA_ARM_DELAY_MS 5000U
#endif
#ifndef SCA_INTER_TRACE_DELAY_MS
#define SCA_INTER_TRACE_DELAY_MS 250U
#endif
#define SCA_MEASUREMENT_TASK_STACK_SIZE 32768
#define SCA_MEASUREMENT_TASK_PRIORITY 5
#define SCA_MEASUREMENT_TASK_CORE 1
#ifndef SCA_TRIGGER_GPIO
#define SCA_TRIGGER_GPIO GPIO_NUM_18
#endif

/*
 * PlatformIO build_flags can override these parameters with
 * -DSCA_WARMUP_COUNT=..., -DSCA_TRACE_COUNT=..., -DSCA_ARM_DELAY_MS=...,
 * -DSCA_INTER_TRACE_DELAY_MS=..., and -DSCA_TRIGGER_GPIO=GPIO_NUM_...
 */

static volatile uint32_t rng_call_count;
static TaskHandle_t mlkem_test_task_handle;
static TaskHandle_t randomized_mlkem_task_handle;
static uint32_t randomized_rng_call_count;
static uint32_t randomized_rng_requested_bytes;
static uint32_t randomized_rng_success_count;
static uint32_t randomized_rng_failure_count;
static portMUX_TYPE mlkem_test_instrumentation_mux =
    portMUX_INITIALIZER_UNLOCKED;

int __real_randombytes(uint8_t *out, size_t outlen);

static void set_mlkem_test_task_handle(TaskHandle_t handle)
{
    portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
    mlkem_test_task_handle = handle;
    portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);
}

static void begin_randomized_instrumentation(TaskHandle_t handle)
{
    portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
    randomized_mlkem_task_handle = handle;
    randomized_rng_call_count = 0;
    randomized_rng_requested_bytes = 0;
    randomized_rng_success_count = 0;
    randomized_rng_failure_count = 0;
    portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);
}

static void finish_randomized_instrumentation(
    uint32_t *call_count,
    uint32_t *requested_bytes,
    uint32_t *success_count,
    uint32_t *failure_count)
{
    portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
    *call_count = randomized_rng_call_count;
    *requested_bytes = randomized_rng_requested_bytes;
    *success_count = randomized_rng_success_count;
    *failure_count = randomized_rng_failure_count;
    randomized_mlkem_task_handle = NULL;
    portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);
}

int __wrap_randombytes(uint8_t *out, size_t outlen)
{
    TaskHandle_t current_task_handle = xTaskGetCurrentTaskHandle();
    TaskHandle_t test_task_handle;
    TaskHandle_t randomized_task_handle;
    int ret;

    portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
    test_task_handle = mlkem_test_task_handle;
    randomized_task_handle = randomized_mlkem_task_handle;
    portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);

    if (test_task_handle != NULL &&
        current_task_handle == test_task_handle) {
        portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
        rng_call_count++;
        portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);
        return PLATFORM_RNG_ERR_NOT_INITIALIZED;
    }

    if (randomized_task_handle != NULL &&
        current_task_handle == randomized_task_handle) {
        portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
        randomized_rng_call_count++;
        randomized_rng_requested_bytes += (uint32_t)outlen;
        portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);

        ret = __real_randombytes(out, outlen);

        portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
        if (ret == 0) {
            randomized_rng_success_count++;
        } else {
            randomized_rng_failure_count++;
        }
        portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);

        return ret;
    }

    return __real_randombytes(out, outlen);
}

static void reset_rng_call_count(void)
{
    portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
    rng_call_count = 0;
    portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);
}

static uint32_t get_rng_call_count(void)
{
    uint32_t count;

    portENTER_CRITICAL(&mlkem_test_instrumentation_mux);
    count = rng_call_count;
    portEXIT_CRITICAL(&mlkem_test_instrumentation_mux);

    return count;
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

int mlkem_randomized_keygen_test(void)
{
    uint8_t pk1[MLKEM768_PUBLICKEYBYTES];
    uint8_t sk1[MLKEM768_SECRETKEYBYTES];
    uint8_t pk2[MLKEM768_PUBLICKEYBYTES];
    uint8_t sk2[MLKEM768_SECRETKEYBYTES];
    uint32_t keypair1_heap_before;
    uint32_t keypair1_heap_after;
    uint32_t keypair2_heap_before;
    uint32_t keypair2_heap_after;
    uint32_t minimum_free_heap;
    uint32_t randomized_rng_callbacks;
    uint32_t randomized_rng_requested_bytes;
    uint32_t randomized_rng_successes;
    uint32_t randomized_rng_failures;
    int64_t keypair1_start_us;
    int64_t keypair1_end_us;
    int64_t keypair2_start_us;
    int64_t keypair2_end_us;
    int keypair1_ret;
    int keypair2_ret;
    bool passed = true;

    begin_randomized_instrumentation(xTaskGetCurrentTaskHandle());

    keypair1_heap_before = esp_get_free_heap_size();
    keypair1_start_us = esp_timer_get_time();
    keypair1_ret = ESP32_MLKEM_NATIVE_MLKEM768_keypair(pk1, sk1);
    keypair1_end_us = esp_timer_get_time();
    keypair1_heap_after = esp_get_free_heap_size();

    keypair2_heap_before = esp_get_free_heap_size();
    keypair2_start_us = esp_timer_get_time();
    keypair2_ret = ESP32_MLKEM_NATIVE_MLKEM768_keypair(pk2, sk2);
    keypair2_end_us = esp_timer_get_time();
    keypair2_heap_after = esp_get_free_heap_size();

    finish_randomized_instrumentation(
        &randomized_rng_callbacks,
        &randomized_rng_requested_bytes,
        &randomized_rng_successes,
        &randomized_rng_failures);
    minimum_free_heap = esp_get_minimum_free_heap_size();

    if (keypair1_ret == 0) {
        ESP_LOGI(TAG, "ML-KEM randomized keypair 1: PASS");
    } else {
        ESP_LOGE(TAG,
                 "ML-KEM randomized keypair 1: FAIL, return code %d",
                 keypair1_ret);
        passed = false;
    }

    if (keypair2_ret == 0) {
        ESP_LOGI(TAG, "ML-KEM randomized keypair 2: PASS");
    } else {
        ESP_LOGE(TAG,
                 "ML-KEM randomized keypair 2: FAIL, return code %d",
                 keypair2_ret);
        passed = false;
    }

    if (keypair1_ret == 0 && keypair2_ret == 0) {
        if (memcmp(pk1, pk2, MLKEM768_PUBLICKEYBYTES) != 0) {
            ESP_LOGI(TAG, "ML-KEM randomized public-key uniqueness: PASS");
        } else {
            ESP_LOGE(TAG, "ML-KEM randomized public-key uniqueness: FAIL");
            passed = false;
        }

        if (memcmp(sk1, sk2, MLKEM768_SECRETKEYBYTES) != 0) {
            ESP_LOGI(TAG, "ML-KEM randomized secret-key uniqueness: PASS");
        } else {
            ESP_LOGE(TAG, "ML-KEM randomized secret-key uniqueness: FAIL");
            passed = false;
        }
    } else {
        ESP_LOGW(TAG,
                 "ML-KEM randomized key uniqueness checks skipped because "
                 "key generation failed");
    }

    /*
     * Pinned mlkem-native v2.1.0 keypair() performs one 64-byte
     * randombytes callback per keypair. KeyGen PCT is disabled, so there
     * are no additional callbacks from encapsulation or decapsulation.
     */
    if (randomized_rng_callbacks ==
            RANDOMIZED_KEYGEN_EXPECTED_CALLBACKS &&
        randomized_rng_requested_bytes ==
            RANDOMIZED_KEYGEN_EXPECTED_REQUESTED_BYTES &&
        randomized_rng_successes ==
            RANDOMIZED_KEYGEN_EXPECTED_SUCCESS_CALLBACKS &&
        randomized_rng_failures ==
            RANDOMIZED_KEYGEN_EXPECTED_FAILURE_CALLBACKS) {
        ESP_LOGI(TAG, "ML-KEM randomized RNG callback statistics: PASS");
    } else {
        ESP_LOGE(TAG, "ML-KEM randomized RNG callback statistics: FAIL");
        passed = false;
    }

    ESP_LOGI(TAG,
             "ML-KEM randomized keypair 1 execution time: %" PRId64 " us",
             keypair1_end_us - keypair1_start_us);
    ESP_LOGI(TAG,
             "ML-KEM randomized keypair 1 free heap before: %" PRIu32
             " bytes",
             keypair1_heap_before);
    ESP_LOGI(TAG,
             "ML-KEM randomized keypair 1 free heap after: %" PRIu32
             " bytes",
             keypair1_heap_after);
    ESP_LOGI(TAG,
             "ML-KEM randomized keypair 2 execution time: %" PRId64 " us",
             keypair2_end_us - keypair2_start_us);
    ESP_LOGI(TAG,
             "ML-KEM randomized keypair 2 free heap before: %" PRIu32
             " bytes",
             keypair2_heap_before);
    ESP_LOGI(TAG,
             "ML-KEM randomized keypair 2 free heap after: %" PRIu32
             " bytes",
             keypair2_heap_after);
    ESP_LOGI(TAG,
             "ML-KEM randomized minimum free heap: %" PRIu32 " bytes",
             minimum_free_heap);
    ESP_LOGI(TAG,
             "ML-KEM randomized RNG callback count: %" PRIu32,
             randomized_rng_callbacks);
    ESP_LOGI(TAG,
             "ML-KEM randomized RNG requested bytes: %" PRIu32,
             randomized_rng_requested_bytes);
    ESP_LOGI(TAG,
             "ML-KEM randomized RNG successful callbacks: %" PRIu32,
             randomized_rng_successes);
    ESP_LOGI(TAG,
             "ML-KEM randomized RNG failed callbacks: %" PRIu32,
             randomized_rng_failures);

    mbedtls_platform_zeroize(pk1, sizeof(pk1));
    mbedtls_platform_zeroize(sk1, sizeof(sk1));
    mbedtls_platform_zeroize(pk2, sizeof(pk2));
    mbedtls_platform_zeroize(sk2, sizeof(sk2));

    return passed ? 0 : -1;
}

int mlkem_randomized_encapsulation_test(void)
{
    uint8_t ciphertext[MLKEM768_CIPHERTEXTBYTES];
    uint8_t encapsulated_ss[MLKEM768_BYTES];
    uint8_t decapsulated_ss[MLKEM768_BYTES];
    uint32_t encap_heap_before;
    uint32_t encap_heap_after;
    uint32_t decap_heap_before = 0;
    uint32_t decap_heap_after = 0;
    uint32_t minimum_free_heap;
    uint32_t randomized_rng_callbacks;
    uint32_t randomized_rng_requested_bytes;
    uint32_t randomized_rng_successes;
    uint32_t randomized_rng_failures;
    int64_t encap_start_us;
    int64_t encap_end_us;
    int64_t decap_start_us = 0;
    int64_t decap_end_us = 0;
    int encap_ret;
    int decap_ret = 0;
    bool passed = true;
    bool decap_performed = false;

    encap_heap_before = esp_get_free_heap_size();
    begin_randomized_instrumentation(xTaskGetCurrentTaskHandle());
    encap_start_us = esp_timer_get_time();
    encap_ret = ESP32_MLKEM_NATIVE_MLKEM768_enc(
        ciphertext,
        encapsulated_ss,
        acvp_keygen_pk);
    encap_end_us = esp_timer_get_time();
    encap_heap_after = esp_get_free_heap_size();

    if (encap_ret == 0) {
        ESP_LOGI(TAG, "ML-KEM randomized encapsulation: PASS");

        decap_heap_before = esp_get_free_heap_size();
        decap_performed = true;
        decap_start_us = esp_timer_get_time();
        decap_ret = ESP32_MLKEM_NATIVE_MLKEM768_dec(
            decapsulated_ss,
            ciphertext,
            acvp_keygen_sk);
        decap_end_us = esp_timer_get_time();
        decap_heap_after = esp_get_free_heap_size();

        if (decap_ret == 0) {
            ESP_LOGI(TAG, "ML-KEM randomized decapsulation: PASS");
        } else {
            ESP_LOGE(TAG,
                     "ML-KEM randomized decapsulation: FAIL, return code %d",
                     decap_ret);
            passed = false;
        }
    } else {
        ESP_LOGE(TAG,
                 "ML-KEM randomized encapsulation: FAIL, return code %d",
                 encap_ret);
        passed = false;
    }

    finish_randomized_instrumentation(
        &randomized_rng_callbacks,
        &randomized_rng_requested_bytes,
        &randomized_rng_successes,
        &randomized_rng_failures);
    minimum_free_heap = esp_get_minimum_free_heap_size();

    if (encap_ret == 0 && decap_ret == 0 && decap_performed) {
        if (memcmp(encapsulated_ss,
                   decapsulated_ss,
                   MLKEM768_BYTES) == 0) {
            ESP_LOGI(TAG,
                     "ML-KEM randomized shared-secret comparison: PASS");
        } else {
            ESP_LOGE(TAG,
                     "ML-KEM randomized shared-secret comparison: FAIL");
            passed = false;
        }
    } else if (encap_ret != 0) {
        ESP_LOGW(TAG,
                 "ML-KEM randomized decapsulation and shared-secret "
                 "comparison skipped because encapsulation failed");
    } else {
        ESP_LOGW(TAG,
                 "ML-KEM randomized shared-secret comparison skipped "
                 "because decapsulation failed");
    }

    if (randomized_rng_callbacks ==
            RANDOMIZED_ENCAP_EXPECTED_CALLBACKS &&
        randomized_rng_requested_bytes ==
            RANDOMIZED_ENCAP_EXPECTED_REQUESTED_BYTES &&
        randomized_rng_successes ==
            RANDOMIZED_ENCAP_EXPECTED_SUCCESS_CALLBACKS &&
        randomized_rng_failures ==
            RANDOMIZED_ENCAP_EXPECTED_FAILURE_CALLBACKS) {
        ESP_LOGI(TAG, "ML-KEM randomized encapsulation RNG statistics: PASS");
    } else {
        ESP_LOGE(TAG, "ML-KEM randomized encapsulation RNG statistics: FAIL");
        passed = false;
    }

    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation execution time: %" PRId64
             " us",
             encap_end_us - encap_start_us);
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation free heap before: %" PRIu32
             " bytes",
             encap_heap_before);
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation free heap after: %" PRIu32
             " bytes",
             encap_heap_after);
    if (decap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM randomized decapsulation execution time: %" PRId64
                 " us",
                 decap_end_us - decap_start_us);
        ESP_LOGI(TAG,
                 "ML-KEM randomized decapsulation free heap before: %" PRIu32
                 " bytes",
                 decap_heap_before);
        ESP_LOGI(TAG,
                 "ML-KEM randomized decapsulation free heap after: %" PRIu32
                 " bytes",
                 decap_heap_after);
    }
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation minimum free heap: %" PRIu32
             " bytes",
             minimum_free_heap);
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation RNG callback count: %" PRIu32,
             randomized_rng_callbacks);
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation RNG requested bytes: %" PRIu32,
             randomized_rng_requested_bytes);
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation RNG successful callbacks: "
             "%" PRIu32,
             randomized_rng_successes);
    ESP_LOGI(TAG,
             "ML-KEM randomized encapsulation RNG failed callbacks: %" PRIu32,
             randomized_rng_failures);

    mbedtls_platform_zeroize(ciphertext, sizeof(ciphertext));
    mbedtls_platform_zeroize(encapsulated_ss, sizeof(encapsulated_ss));
    mbedtls_platform_zeroize(decapsulated_ss, sizeof(decapsulated_ss));

    return passed ? 0 : -1;
}

int mlkem_randomized_kem_integration_test(void)
{
    uint8_t pk[MLKEM768_PUBLICKEYBYTES];
    uint8_t sk[MLKEM768_SECRETKEYBYTES];
    uint8_t ciphertext[MLKEM768_CIPHERTEXTBYTES];
    uint8_t encapsulated_ss[MLKEM768_BYTES];
    uint8_t decapsulated_ss[MLKEM768_BYTES];
    uint32_t keygen_heap_before;
    uint32_t keygen_heap_after;
    uint32_t encap_heap_before = 0;
    uint32_t encap_heap_after = 0;
    uint32_t decap_heap_before = 0;
    uint32_t decap_heap_after = 0;
    uint32_t minimum_free_heap;
    uint32_t randomized_rng_callbacks;
    uint32_t randomized_rng_requested_bytes;
    uint32_t randomized_rng_successes;
    uint32_t randomized_rng_failures;
    int64_t keygen_start_us;
    int64_t keygen_end_us;
    int64_t encap_start_us = 0;
    int64_t encap_end_us = 0;
    int64_t decap_start_us = 0;
    int64_t decap_end_us = 0;
    int keygen_ret;
    int encap_ret = 0;
    int decap_ret = 0;
    bool passed = true;
    bool encap_performed = false;
    bool decap_performed = false;

    keygen_heap_before = esp_get_free_heap_size();
    begin_randomized_instrumentation(xTaskGetCurrentTaskHandle());
    keygen_start_us = esp_timer_get_time();
    keygen_ret = ESP32_MLKEM_NATIVE_MLKEM768_keypair(pk, sk);
    keygen_end_us = esp_timer_get_time();
    keygen_heap_after = esp_get_free_heap_size();

    if (keygen_ret == 0) {
        ESP_LOGI(TAG, "ML-KEM randomized KEM integration keygen: PASS");

        encap_heap_before = esp_get_free_heap_size();
        encap_performed = true;
        encap_start_us = esp_timer_get_time();
        encap_ret = ESP32_MLKEM_NATIVE_MLKEM768_enc(
            ciphertext,
            encapsulated_ss,
            pk);
        encap_end_us = esp_timer_get_time();
        encap_heap_after = esp_get_free_heap_size();

        if (encap_ret == 0) {
            ESP_LOGI(TAG,
                     "ML-KEM randomized KEM integration encapsulation: PASS");

            decap_heap_before = esp_get_free_heap_size();
            decap_performed = true;
            decap_start_us = esp_timer_get_time();
            decap_ret = ESP32_MLKEM_NATIVE_MLKEM768_dec(
                decapsulated_ss,
                ciphertext,
                sk);
            decap_end_us = esp_timer_get_time();
            decap_heap_after = esp_get_free_heap_size();

            if (decap_ret == 0) {
                ESP_LOGI(TAG,
                         "ML-KEM randomized KEM integration decapsulation: "
                         "PASS");
            } else {
                ESP_LOGE(TAG,
                         "ML-KEM randomized KEM integration decapsulation: "
                         "FAIL, return code %d",
                         decap_ret);
                passed = false;
            }
        } else {
            ESP_LOGE(TAG,
                     "ML-KEM randomized KEM integration encapsulation: "
                     "FAIL, return code %d",
                     encap_ret);
            passed = false;
        }
    } else {
        ESP_LOGE(TAG,
                 "ML-KEM randomized KEM integration keygen: "
                 "FAIL, return code %d",
                 keygen_ret);
        passed = false;
    }

    finish_randomized_instrumentation(
        &randomized_rng_callbacks,
        &randomized_rng_requested_bytes,
        &randomized_rng_successes,
        &randomized_rng_failures);
    minimum_free_heap = esp_get_minimum_free_heap_size();

    if (keygen_ret == 0 && encap_ret == 0 && decap_ret == 0 &&
        decap_performed) {
        if (memcmp(encapsulated_ss,
                   decapsulated_ss,
                   MLKEM768_BYTES) == 0) {
            ESP_LOGI(TAG,
                     "ML-KEM randomized KEM integration shared-secret "
                     "comparison: PASS");
        } else {
            ESP_LOGE(TAG,
                     "ML-KEM randomized KEM integration shared-secret "
                     "comparison: FAIL");
            passed = false;
        }
    } else if (keygen_ret != 0) {
        ESP_LOGW(TAG,
                 "ML-KEM randomized KEM integration encapsulation, "
                 "decapsulation, and shared-secret comparison skipped "
                 "because key generation failed");
    } else if (encap_ret != 0) {
        ESP_LOGW(TAG,
                 "ML-KEM randomized KEM integration decapsulation and "
                 "shared-secret comparison skipped because encapsulation "
                 "failed");
    } else {
        ESP_LOGW(TAG,
                 "ML-KEM randomized KEM integration shared-secret "
                 "comparison skipped because decapsulation failed");
    }

    if (randomized_rng_callbacks ==
            RANDOMIZED_KEM_INTEGRATION_EXPECTED_CALLBACKS &&
        randomized_rng_requested_bytes ==
            RANDOMIZED_KEM_INTEGRATION_EXPECTED_REQUESTED_BYTES &&
        randomized_rng_successes ==
            RANDOMIZED_KEM_INTEGRATION_EXPECTED_SUCCESS_CALLBACKS &&
        randomized_rng_failures ==
            RANDOMIZED_KEM_INTEGRATION_EXPECTED_FAILURE_CALLBACKS) {
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration RNG statistics: PASS");
    } else {
        ESP_LOGE(TAG,
                 "ML-KEM randomized KEM integration RNG statistics: FAIL");
        passed = false;
    }

    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration keygen execution time: "
             "%" PRId64 " us",
             keygen_end_us - keygen_start_us);
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration keygen free heap before: "
             "%" PRIu32 " bytes",
             keygen_heap_before);
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration keygen free heap after: "
             "%" PRIu32 " bytes",
             keygen_heap_after);
    if (encap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration encapsulation execution "
                 "time: %" PRId64 " us",
                 encap_end_us - encap_start_us);
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration encapsulation free heap "
                 "before: %" PRIu32 " bytes",
                 encap_heap_before);
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration encapsulation free heap "
                 "after: %" PRIu32 " bytes",
                 encap_heap_after);
    }
    if (decap_performed) {
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration decapsulation execution "
                 "time: %" PRId64 " us",
                 decap_end_us - decap_start_us);
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration decapsulation free heap "
                 "before: %" PRIu32 " bytes",
                 decap_heap_before);
        ESP_LOGI(TAG,
                 "ML-KEM randomized KEM integration decapsulation free heap "
                 "after: %" PRIu32 " bytes",
                 decap_heap_after);
    }
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration minimum free heap: %" PRIu32
             " bytes",
             minimum_free_heap);
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration RNG callback count: %" PRIu32,
             randomized_rng_callbacks);
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration RNG requested bytes: "
             "%" PRIu32,
             randomized_rng_requested_bytes);
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration RNG successful callbacks: "
             "%" PRIu32,
             randomized_rng_successes);
    ESP_LOGI(TAG,
             "ML-KEM randomized KEM integration RNG failed callbacks: "
             "%" PRIu32,
             randomized_rng_failures);

    mbedtls_platform_zeroize(pk, sizeof(pk));
    mbedtls_platform_zeroize(sk, sizeof(sk));
    mbedtls_platform_zeroize(ciphertext, sizeof(ciphertext));
    mbedtls_platform_zeroize(encapsulated_ss, sizeof(encapsulated_ss));
    mbedtls_platform_zeroize(decapsulated_ss, sizeof(decapsulated_ss));

    return passed ? 0 : -1;
}

#if SCA_MEASUREMENT_MODE == 1
static void mlkem_sca_measurement_task(void *argument)
{
    uint8_t shared_secret[MLKEM768_BYTES];
    uint32_t successful_traces = 0;
    uint32_t failed_traces = 0;
    uint32_t completed_decapsulations = 0;
    uint64_t decap_duration_sum_us = 0;
    int64_t min_decap_duration_us = 0;
    int64_t max_decap_duration_us = 0;
    UBaseType_t stack_min_free_bytes;
    int64_t decap_start_us;
    int64_t decap_end_us;
    int64_t decap_duration_us;
    int decap_ret;
    esp_err_t gpio_err;
    bool passed = true;
    bool decap_performed;
    bool trigger_control_ok;
    bool comparison_ok;

    (void)argument;

    gpio_config_t gpio_cfg = {
        .pin_bit_mask = (1ULL << SCA_TRIGGER_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    gpio_err = gpio_config(&gpio_cfg);
    if (gpio_err != ESP_OK) {
        ESP_LOGE(TAG,
                 "SCA measurement GPIO configuration failed: %s",
                 esp_err_to_name(gpio_err));
        gpio_set_level(SCA_TRIGGER_GPIO, 0);
        failed_traces = SCA_TRACE_COUNT;
        passed = false;
        goto cleanup;
    }

    gpio_err = gpio_set_level(SCA_TRIGGER_GPIO, 0);
    if (gpio_err != ESP_OK) {
        ESP_LOGE(TAG,
                 "SCA measurement GPIO initial LOW failed: %s",
                 esp_err_to_name(gpio_err));
        failed_traces = SCA_TRACE_COUNT;
        passed = false;
        goto cleanup;
    }

    ESP_LOGI(TAG, "SCA measurement mode active");
    ESP_LOGI(TAG, "SCA target operation: ML-KEM-768 decapsulation");
    ESP_LOGI(TAG,
             "SCA CPU frequency: %d MHz",
             esp_clk_cpu_freq() / 1000000);
    ESP_LOGI(TAG,
             "SCA ESP-IDF version: %s",
             esp_get_idf_version());
    ESP_LOGI(TAG,
             "SCA compiler version: %s",
             __VERSION__);
    ESP_LOGI(TAG,
             "SCA FreeRTOS tick frequency: %" PRIu32 " Hz",
             (uint32_t)configTICK_RATE_HZ);
    ESP_LOGI(TAG,
             "SCA actual task core: %d",
             (int)xTaskGetCoreID(NULL));
    ESP_LOGI(TAG,
             "SCA configured task core: %d",
             SCA_MEASUREMENT_TASK_CORE);
    ESP_LOGI(TAG,
             "SCA actual task priority: %" PRIu32,
             (uint32_t)uxTaskPriorityGet(NULL));
    ESP_LOGI(TAG,
             "SCA measurement task stack size: %d bytes",
             SCA_MEASUREMENT_TASK_STACK_SIZE);
    ESP_LOGI(TAG,
             "SCA trigger GPIO: %" PRIu32,
             (uint32_t)SCA_TRIGGER_GPIO);
    ESP_LOGI(TAG,
             "SCA warm-up count: %" PRIu32,
             (uint32_t)SCA_WARMUP_COUNT);
    ESP_LOGI(TAG,
             "SCA requested traces: %" PRIu32,
             (uint32_t)SCA_TRACE_COUNT);
    ESP_LOGI(TAG,
             "SCA arm delay: %" PRIu32 " ms",
             (uint32_t)SCA_ARM_DELAY_MS);
    ESP_LOGI(TAG,
             "SCA inter-trace delay: %" PRIu32 " ms",
             (uint32_t)SCA_INTER_TRACE_DELAY_MS);
    ESP_LOGI(TAG, "SCA oscilloscope should be armed");

    for (uint32_t warmup_iteration = 0;
         warmup_iteration < SCA_WARMUP_COUNT;
         warmup_iteration++) {
        decap_ret = ESP32_MLKEM_NATIVE_MLKEM768_dec(
            shared_secret,
            acvp_decap_ct,
            acvp_decap_sk);
        if (decap_ret == 0 &&
            memcmp(shared_secret,
                   acvp_decap_ss,
                   MLKEM768_BYTES) == 0) {
            ESP_LOGI(TAG, "SCA warm-up decapsulation: PASS");
        } else {
            ESP_LOGE(TAG, "SCA warm-up decapsulation: FAIL");
            mbedtls_platform_zeroize(shared_secret, sizeof(shared_secret));
            passed = false;
            goto cleanup;
        }
        mbedtls_platform_zeroize(shared_secret, sizeof(shared_secret));
    }

    vTaskDelay(pdMS_TO_TICKS(SCA_ARM_DELAY_MS));

    for (uint32_t iteration = 0;
         iteration < SCA_TRACE_COUNT;
         iteration++) {
        mbedtls_platform_zeroize(shared_secret, sizeof(shared_secret));
        decap_performed = false;
        trigger_control_ok = true;
        comparison_ok = false;
        decap_ret = 0;
        gpio_err = gpio_set_level(SCA_TRIGGER_GPIO, 1);

        if (gpio_err != ESP_OK) {
            trigger_control_ok = false;
            gpio_set_level(SCA_TRIGGER_GPIO, 0);
            ESP_LOGE(TAG,
                     "SCA trace %" PRIu32 " GPIO HIGH failed: %s",
                     iteration + 1,
                     esp_err_to_name(gpio_err));
        } else {
            /*
             * The recorded value is a software-measured elapsed interval
             * around the decapsulation API call, not an exact count of CPU
             * execution cycles spent exclusively inside the function.
             * esp_timer_get_time() has finite API overhead and 1-us timing
             * accuracy. Both timestamp operations occur while the configured
             * trigger GPIO is HIGH. The physical trigger GPIO HIGH-to-LOW
             * pulse also includes GPIO driver overhead. Measure the actual
             * electrical pulse width with an oscilloscope or logic analyzer.
             */
            decap_start_us = esp_timer_get_time();
            decap_ret = ESP32_MLKEM_NATIVE_MLKEM768_dec(
                shared_secret,
                acvp_decap_ct,
                acvp_decap_sk);
            decap_end_us = esp_timer_get_time();
            decap_duration_us = decap_end_us - decap_start_us;
            gpio_err = gpio_set_level(SCA_TRIGGER_GPIO, 0);

            if (gpio_err != ESP_OK) {
                trigger_control_ok = false;
                gpio_set_level(SCA_TRIGGER_GPIO, 0);
                ESP_LOGE(TAG,
                         "SCA trace %" PRIu32 " GPIO LOW failed: %s",
                         iteration + 1,
                         esp_err_to_name(gpio_err));
            }

            decap_performed = true;
            if (decap_ret == 0) {
                comparison_ok =
                    memcmp(shared_secret,
                           acvp_decap_ss,
                           MLKEM768_BYTES) == 0;
            }

            completed_decapsulations++;
            decap_duration_sum_us += (uint64_t)decap_duration_us;
            if (completed_decapsulations == 1 ||
                decap_duration_us < min_decap_duration_us) {
                min_decap_duration_us = decap_duration_us;
            }
            if (completed_decapsulations == 1 ||
                decap_duration_us > max_decap_duration_us) {
                max_decap_duration_us = decap_duration_us;
            }
        }

        if (decap_performed) {
            ESP_LOGI(TAG,
                     "SCA trace %" PRIu32 " decapsulation return: %d",
                     iteration + 1,
                     decap_ret);
        } else {
            ESP_LOGI(TAG,
                     "SCA trace %" PRIu32 " decapsulation return: SKIPPED",
                     iteration + 1);
        }

        if (decap_performed && decap_ret == 0) {
            ESP_LOGI(TAG,
                     "SCA trace %" PRIu32
                     " shared-secret comparison: %s",
                     iteration + 1,
                     comparison_ok ? "PASS" : "FAIL");
        } else {
            ESP_LOGI(TAG,
                     "SCA trace %" PRIu32
                     " shared-secret comparison: SKIPPED",
                     iteration + 1);
        }

        if (decap_performed) {
            ESP_LOGI(TAG,
                     "SCA trace %" PRIu32
                     " software decapsulation duration: %" PRId64 " us",
                     iteration + 1,
                     decap_duration_us);
        }

        if (trigger_control_ok &&
            decap_performed &&
            decap_ret == 0 &&
            comparison_ok) {
            successful_traces++;
        } else {
            failed_traces++;
            passed = false;
            break;
        }

        if (iteration + 1 < SCA_TRACE_COUNT) {
            vTaskDelay(pdMS_TO_TICKS(SCA_INTER_TRACE_DELAY_MS));
        }
    }

cleanup:
    gpio_set_level(SCA_TRIGGER_GPIO, 0);
    mbedtls_platform_zeroize(shared_secret, sizeof(shared_secret));
    stack_min_free_bytes = uxTaskGetStackHighWaterMark(NULL);

    ESP_LOGI(TAG,
             "SCA total requested traces: %" PRIu32,
             (uint32_t)SCA_TRACE_COUNT);
    ESP_LOGI(TAG,
             "SCA successful traces: %" PRIu32,
             successful_traces);
    ESP_LOGI(TAG,
             "SCA failed traces: %" PRIu32,
             failed_traces);
    if (completed_decapsulations > 0) {
        ESP_LOGI(TAG,
                 "SCA minimum software decapsulation duration: %" PRId64
                 " us",
                 min_decap_duration_us);
        ESP_LOGI(TAG,
                 "SCA maximum software decapsulation duration: %" PRId64
                 " us",
                 max_decap_duration_us);
        ESP_LOGI(TAG,
                 "SCA average software decapsulation duration: %" PRIu64
                 " us",
                 decap_duration_sum_us / completed_decapsulations);
    } else {
        ESP_LOGI(TAG,
                 "SCA software decapsulation duration: unavailable");
    }
    ESP_LOGI(TAG,
             "SCA measurement task minimum free stack: %" PRIu32 " bytes",
             (uint32_t)stack_min_free_bytes);

    if (passed && successful_traces == SCA_TRACE_COUNT) {
        ESP_LOGI(TAG, "SCA overall measurement result: PASS");
    } else {
        ESP_LOGE(TAG, "SCA overall measurement result: FAIL");
    }

    vTaskDelete(NULL);
}

int mlkem_sca_measurement_start(void)
{
    BaseType_t result = xTaskCreatePinnedToCore(
        mlkem_sca_measurement_task,
        "mlkem_sca",
        SCA_MEASUREMENT_TASK_STACK_SIZE,
        NULL,
        SCA_MEASUREMENT_TASK_PRIORITY,
        NULL,
        SCA_MEASUREMENT_TASK_CORE);

    return result == pdPASS ? 0 : -1;
}
#endif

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
