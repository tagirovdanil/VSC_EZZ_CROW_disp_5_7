#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "bsp_display.h"
#include "ui.h"

static const char *TAG = "APP";

// Пины шины I2C тача на CrowPanel (ESP32-S3)
#define APP_I2C_SDA    19
#define APP_I2C_SCL    20
#define APP_TOUCH_RST  (-1)   // отдельного пина сброса нет — GT911 сбрасывается по I2C

void app_main(void)
{
    const bsp_display_cfg_t display_cfg = {
        .i2c_sda   = APP_I2C_SDA,
        .i2c_scl   = APP_I2C_SCL,
        .touch_rst = APP_TOUCH_RST,
    };

    // bsp_display_start() сам вызовет ui_init() (в отдельной задаче с большим
    // стеком) до первого кадра, поэтому интерфейс из EEZ Studio сразу попадает
    // в стартовое изображение.
    lv_display_t *disp = bsp_display_start(&display_cfg, ui_init);
    if (disp == NULL) {
        ESP_LOGE(TAG, "Дисплей не инициализирован — дальше работать нечем");
        return;
    }

    // EEZ: периодный тик интерфейса (eez_flow_tick + tick_screen)
    // выполняется в задаче LVGL, поэтому достаточно просто подписать колбэк.
    bsp_display_set_ui_tick(ui_tick);

    ESP_LOGI(TAG, "Дисплей готов, UI запущен");

    // Здесь начинается прикладная логика: задачи, протоколы, кнопки и т.п.
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
