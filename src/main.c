#include <inttypes.h>

#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "phase1"
#define GPIO_OUTPUT_PIN GPIO_NUM_18
#define GPIO_TOGGLE_INTERVAL_MS 1000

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

void app_main(void)
{
    esp_chip_info_t chip_info;
    uint32_t flash_size = 0;
    esp_err_t err;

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
}