#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#include "bsp_pins.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================
//  BSP дисплея CrowPanel: RGB-панель + тач GT911 + порт LVGL
// ============================================================

typedef struct {
    int i2c_sda;     // SDA шины I2C0 (тач)
    int i2c_scl;     // SCL шины I2C0 (тач)
    int touch_rst;   // пин сброса GT911 или -1, если не разведён
} bsp_display_cfg_t;

// Колбэк создания интерфейса (обычно ui_init из EEZ Studio).
// Вызывается внутри bsp_display_start() до первого кадра.
typedef void (*bsp_ui_init_cb_t)(void);

/**
 * Полная инициализация дисплея: питание/подсветка, RGB-панель, I2C, GT911,
 * LVGL (два draw-буфера в PSRAM), задача lv_timer_handler.
 *
 * @param cfg         пины I2C и сброса тача (не NULL)
 * @param ui_init_cb  создание UI; допускается NULL
 * @return            указатель на дисплей LVGL или NULL при ошибке
 */
lv_display_t *bsp_display_start(const bsp_display_cfg_t *cfg,
                                bsp_ui_init_cb_t ui_init_cb);

/**
 * Необязательный периодический «тик» интерфейса (обычно ui_tick из
 * EEZ Studio). Вызывается в задаче LVGL, под мьютексом, каждые
 * BSP_LVGL_TASK_PERIOD_MS. Без него eez_flow_tick() не выполняется и
 * логика/анимации из EEZ не работают.
 */
void bsp_display_set_ui_tick(bsp_ui_init_cb_t ui_tick_cb);

/** Включить / выключить подсветку. */
void bsp_display_backlight(bool on);

/** Дисплей LVGL трогать только под блокировкой (LVGL 9 не потокобезопасен). */
bool bsp_display_lock(uint32_t timeout_ms);
void bsp_display_unlock(void);

/** Шина I2C0, на которой уже висит тач (для своей периферии). */
esp_err_t bsp_i2c_get_bus_handle(void **bus_handle);

/** Хэндл RGB-панели (например, для esp_lcd_panel_draw_bitmap). */
esp_err_t bsp_display_get_panel(void **panel_handle);

#ifdef __cplusplus
}
#endif
