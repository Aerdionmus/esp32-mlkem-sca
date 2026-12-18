#include <inttypes.h>

#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mlkem_test.h"
#include "platform_rng.h"

#ifndef SCA_MEASUREMENT_MODE
#define SCA_MEASUREMENT_MODE 0
#endif

#define TAG "phase1"
#define GPIO_OUTPUT_PIN GPIO_NUM_18
#define GPIO_TOGGLE_INTERVAL_MS 1000
#define RNG_OWNER_TASK_STACK_SIZE 32768
#define RNG_SMOKE_TASK_PRIORITY 5
#define RNG_SMOKE_32_BYTES 32
#define RNG_SMOKE_64_BYTES 64
#define RNG_NON_OWNER_TEST_TASK_STACK_SIZE 2048
#define RNG_NON_OWNER_TEST_TIMEOUT_MS 1000U

extern int randombytes(uint8_t *out, size_t outlen);

static void rng_non_owner_test_task(void *argument)
{
    uint8_t output[RNG_SMOKE_32_BYTES];
    int result;
    uint32_t test_result;

    result = platform_rng_get_bytes(output, sizeof(output));
    test_result =
        result == PLATFORM_RNG_ERR_NOT_OWNER ? 1U : 2U;
    xTaskNotify(
        (TaskHandle_t)argument,
        test_result,
        eSetValueWithOverwrite);
    vTaskDelete(NULL);
}

static const char *chip_model_name(esp_chip_model_t model)
{
    switch (model) {
    case CHIP_ESP32:
        return "ESP32";
    default:
        return "Unknown";
    }
}

static esp_err_t set_gpio_state(uint32_t level)
{
    esp_err_t err = gpio_set_level(GPIO_OUTPUT_PIN, level);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gpio_set_level failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "GPIO18 state: %s", gpio_get_level(GPIO_OUTPUT_PIN) ? "HIGH" : "LOW");
    return ESP_OK;
}

static void rng_smoke_task(void *argument)
{
    uint8_t direct_32[RNG_SMOKE_32_BYTES];
    uint8_t direct_64[RNG_SMOKE_64_BYTES];
    uint8_t callback_32[RNG_SMOKE_32_BYTES];
    uint8_t callback_64[RNG_SMOKE_64_BYTES];
    uint32_t free_heap_before;
    uint32_t free_heap_after_init;
    uint32_t minimum_free_heap;
    UBaseType_t stack_min_free_bytes;
    int64_t init_start_us;
    int64_t init_end_us;
    int64_t direct_32_start_us = 0;
    int64_t direct_32_end_us = 0;
    int64_t direct_64_start_us = 0;
    int64_t direct_64_end_us = 0;
    TaskHandle_t owner_task_handle;
    BaseType_t non_owner_task_result;
    uint32_t non_owner_test_result;
    int ret;
    bool passed = true;

    (void)argument;

    owner_task_handle = xTaskGetCurrentTaskHandle();
    free_heap_before = esp_get_free_heap_size();

    init_start_us = esp_timer_get_time();
    ret = platform_rng_init();
    init_end_us = esp_timer_get_time();
    if (ret != 0) {
        ESP_LOGE(TAG, "RNG smoke test: init failed with %d", ret);
        passed = false;
    }

    free_heap_after_init = esp_get_free_heap_size();

    if (passed) {
        non_owner_task_result = xTaskCreate(
            rng_non_owner_test_task,
            "rng_non_owner",
            RNG_NON_OWNER_TEST_TASK_STACK_SIZE,
            (void *)owner_task_handle,
            RNG_SMOKE_TASK_PRIORITY,
            NULL);
        if (non_owner_task_result != pdPASS) {
            ESP_LOGE(TAG,
                     "RNG ownership test: unable to create non-owner task");
            passed = false;
        } else {
            non_owner_test_result = ulTaskNotifyTake(
                pdTRUE,
                pdMS_TO_TICKS(RNG_NON_OWNER_TEST_TIMEOUT_MS));
            if (non_owner_test_result == 1U) {
                ESP_LOGI(TAG,
                         "RNG ownership test: non-owner request rejected");
            } else if (non_owner_test_result == 2U) {
                ESP_LOGE(TAG,
                         "RNG ownership test: non-owner request unexpected "
                         "result");
                passed = false;
            } else {
                ESP_LOGE(TAG,
                         "RNG ownership test: non-owner task timed out");
                passed = false;
            }
        }
    }

    if (passed) {
        direct_32_start_us = esp_timer_get_time();
        ret = platform_rng_get_bytes(direct_32, sizeof(direct_32));
        direct_32_end_us = esp_timer_get_time();
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: 32-byte generation failed with %d",
                     ret);
            passed = false;
        }
    }

    if (passed) {
        direct_64_start_us = esp_timer_get_time();
        ret = platform_rng_get_bytes(direct_64, sizeof(direct_64));
        direct_64_end_us = esp_timer_get_time();
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: 64-byte generation failed with %d",
                     ret);
            passed = false;
        }
    }

    if (passed) {
        ret = randombytes(callback_32, sizeof(callback_32));
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: 32-byte callback failed with %d",
                     ret);
            passed = false;
        }
    }

    if (passed) {
        ret = randombytes(callback_64, sizeof(callback_64));
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: 64-byte callback failed with %d",
                     ret);
            passed = false;
        }
    }

    if (passed) {
        ret = mlkem_randomized_keygen_test();
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: randomized ML-KEM keygen failed");
            passed = false;
        }
    }

    if (passed) {
        ret = mlkem_randomized_encapsulation_test();
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: randomized ML-KEM encapsulation failed");
            passed = false;
        }
    }

    if (passed) {
        ret = mlkem_randomized_kem_integration_test();
        if (ret != 0) {
            ESP_LOGE(TAG,
                     "RNG smoke test: randomized ML-KEM integration failed");
            passed = false;
        }
    }

    minimum_free_heap = esp_get_minimum_free_heap_size();
    platform_rng_deinit();

    ESP_LOGI(TAG,
             "RNG free heap before init: %" PRIu32 " bytes",
             free_heap_before);
    ESP_LOGI(TAG,
             "RNG free heap after init: %" PRIu32 " bytes",
             free_heap_after_init);
    ESP_LOGI(TAG,
             "RNG minimum free heap: %" PRIu32 " bytes",
             minimum_free_heap);
    ESP_LOGI(TAG,
             "RNG CTR-DRBG init time: %" PRId64 " us",
             init_end_us - init_start_us);

    if (passed) {
        ESP_LOGI(TAG,
                 "RNG 32-byte generation time: %" PRId64 " us",
                 direct_32_end_us - direct_32_start_us);
        ESP_LOGI(TAG,
                 "RNG 64-byte generation time: %" PRId64 " us",
                 direct_64_end_us - direct_64_start_us);
    }

    stack_min_free_bytes = uxTaskGetStackHighWaterMark(NULL);
    ESP_LOGI(TAG,
             "RNG owner task stack size: %d bytes",
             RNG_OWNER_TASK_STACK_SIZE);
    ESP_LOGI(TAG,
             "RNG owner task minimum free stack: %" PRIu32 " bytes",
             (uint32_t)stack_min_free_bytes);

    if (passed) {
        ESP_LOGI(TAG, "RNG smoke test: PASS");
    } else {
        ESP_LOGE(TAG, "RNG smoke test: FAIL");
    }

    vTaskDelete(NULL);
}

void app_main(void)
{
#if SCA_MEASUREMENT_MODE == 1
    int measurement_result = mlkem_sca_measurement_start();

    if (measurement_result != 0) {
        ESP_LOGE(TAG, "Unable to create SCA measurement task");
    }
    return;
#else
    esp_chip_info_t chip_info;
    uint32_t flash_size = 0;
    esp_err_t err;
    BaseType_t rng_task_result;
    int mlkem_test_result;

    mlkem_test_result = mlkem_test_start();
    if (mlkem_test_result != 0) {
        ESP_LOGE(TAG, "Unable to create ML-KEM test task");
    }

    rng_task_result = xTaskCreate(
        rng_smoke_task,
        "rng_smoke",
        RNG_OWNER_TASK_STACK_SIZE,
        NULL,
        RNG_SMOKE_TASK_PRIORITY,
        NULL);
    if (rng_task_result != pdPASS) {
        ESP_LOGE(TAG, "Unable to create RNG smoke-test task");
    }

    ESP_LOGI(TAG, "ML-KEM-768 Phase 1 hardware verification firmware starting");

    esp_chip_info(&chip_info);
    ESP_LOGI(TAG, "Chip model: %s", chip_model_name(chip_info.model));
    ESP_LOGI(TAG, "Chip revision: %" PRIu16, chip_info.revision);
    ESP_LOGI(TAG, "CPU cores: %" PRIu8, chip_info.cores);
    ESP_LOGI(TAG, "Available free heap: %" PRIu32 " bytes",
             esp_get_free_heap_size());
    ESP_LOGI(TAG, "Minimum free heap: %" PRIu32 " bytes",
             esp_get_minimum_free_heap_size());

    if (esp_flash_default_chip == NULL) {
        ESP_LOGE(TAG, "Flash chip handle is unavailable");
    } else {
        err = esp_flash_get_physical_size(esp_flash_default_chip, &flash_size);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Flash capacity: %" PRIu32 " bytes", flash_size);
        } else {
            ESP_LOGE(TAG, "Unable to read flash capacity: %s", esp_err_to_name(err));
        }
    }

    gpio_config_t gpio_cfg = {
        .pin_bit_mask = (1ULL << GPIO_OUTPUT_PIN),
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    err = gpio_config(&gpio_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gpio_config failed: %s", esp_err_to_name(err));
        return;
    }

    /* Start GPIO18 at LOW and report its actual level. */
    if (set_gpio_state(0) != ESP_OK) {
        return;
    }

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(GPIO_TOGGLE_INTERVAL_MS));
        if (set_gpio_state(1) != ESP_OK) {
            ESP_LOGE(TAG, "Stopping GPIO test after output failure");
            return;
        }

        vTaskDelay(pdMS_TO_TICKS(GPIO_TOGGLE_INTERVAL_MS));
        if (set_gpio_state(0) != ESP_OK) {
            ESP_LOGE(TAG, "Stopping GPIO test after output failure");
            return;
        }
    }
#endif
}