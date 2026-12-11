/*
 * BSP дисплея CrowPanel (ESP32-S3): RGB-панель, подсветка, I2C, GT911,
 * порт LVGL 8. Никакой прикладной логики и никакой зависимости от UI —
 * интерфейс подключается колбэком ui_init().
 */

#include "bsp_display.h"

#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "BSP";

// Тик LVGL и период задачи отрисовки, мс
#define BSP_LVGL_TICK_MS        5
#define BSP_LVGL_TASK_PERIOD_MS 10

// Высота одного draw-буфера LVGL в PARTIAL-режиме (строк экрана).
// Буферы кладём во ВНУТРЕННЮЮ RAM: тогда отрисовка вообще не трогает PSRAM,
// и bounce-ISR (он читает фреймбуфер из PSRAM) не голодает. При буферах в
// PSRAM каждый flush + рендер занимают шину, ISR не успевает, драйвер
// перезапускает кадр — и картинка «скачет» на 1-2 чанка bounce-буфера.
// Если внутренней RAM не хватает, bsp_display_start() сам уменьшит высоту
// (24 → 16 → 10 строк).
#define BSP_LVGL_DRAW_LINES     8

// Bounce-буфер ОБЯЗАТЕЛЕН для этой платы: без него LCD-DMA не тянет поток
// 800×480×2 байта из PSRAM — экран либо в «ряби», либо чёрный (проверено).
// 1 — включён (штатный режим), 0 — только для экспериментов.
#define BSP_LCD_USE_BOUNCE      1

// Диагностика в flush_cb. В РАБОЧЕЙ прошивке обязана быть 0.
// ESP_LOGD в момент обновления кадра уходит в UART на 115200 — это ~4-5 мс
// блокировки задачи LVGL, сбивает фазу bounce/DMA, и изображение «дёргается»
// с частотой логов. Включать только локально для отладки.
#define BSP_DIAG_FLUSH_LOG      0

// Печать числа перезапусков передачи RGB-драйвера (underrun'ы).
// В рабочей прошивке 0: лог в UART слегка влияет на тайминги.
// Включать 1 при диагностике артефактов: показывает, идут ли недоборы кадра.
#define BSP_DIAG_RESTART_LOG    0

// Постоянный «анти-скролл»: обход дерева раз в 50 мс и принудительный сброс
// скролла у всех объектов. Гипотеза «картинка уползает из-за прокрутки UI»
// на железе не подтвердилась, а обход дерева мешает обработке ввода —
// в рабочей прошивке 0.
#define BSP_ANTI_SCROLL         0

// Принудительный esp_cache_msync фреймбуфера в flush_cb. В bounce-режиме
// (BSP_LCD_USE_BOUNCE=1) НЕ требуется и только нагружает PSRAM; включать
// имеет смысл лишь при экспериментах без bounce-буфера.
#define BSP_FB_MSYNC            0

static esp_lcd_panel_handle_t  s_panel      = NULL;
static esp_lcd_touch_handle_t  s_touch      = NULL;
static i2c_master_bus_handle_t s_i2c_bus    = NULL;
static lv_display_t           *s_disp       = NULL;
static SemaphoreHandle_t       s_lvgl_mutex = NULL;

// Кадровый буфер панели (в PSRAM).
static void                   *s_fb          = NULL;
// Байт на пиксель в кадровом буфере (RGB565 = 2)
#define BSP_LCD_BYTES_PER_PIXEL  2

// Необязательный тик UI (обычно ui_tick из EEZ Studio): вызывается
// в задаче LVGL под тем же мьютексом, что и lv_timer_handler().
static bsp_ui_init_cb_t        s_ui_tick_cb = NULL;

/* ============================================================
 *  I2C: аварийное восстановление шины (SDA залип в LOW)
 * ============================================================ */
static void i2c_bus_recovery(int sda_gpio, int scl_gpio)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << sda_gpio) | (1ULL << scl_gpio),
        .mode         = GPIO_MODE_OUTPUT_OD,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&io_conf);

    gpio_set_level(sda_gpio, 1);
    gpio_set_level(scl_gpio, 1);
    vTaskDelay(pdMS_TO_TICKS(1));
    if (gpio_get_level(sda_gpio)) {
        ESP_LOGD(TAG, "Шина I2C свободна");
        return;
    }

    ESP_LOGW(TAG, "Шина I2C зависла (SDA=LOW), восстанавливаю...");
    for (int i = 0; i < 9; i++) {
        gpio_set_level(scl_gpio, 0);
        esp_rom_delay_us(10);
        gpio_set_level(scl_gpio, 1);
        esp_rom_delay_us(10);
        if (gpio_get_level(sda_gpio)) break;
    }
    // STOP: SDA LOW -> HIGH при SCL HIGH
    gpio_set_level(scl_gpio, 0);
    esp_rom_delay_us(10);
    gpio_set_level(sda_gpio, 0);
    esp_rom_delay_us(10);
    gpio_set_level(scl_gpio, 1);
    esp_rom_delay_us(10);
    gpio_set_level(sda_gpio, 1);
    esp_rom_delay_us(10);
    ESP_LOGI(TAG, "Шина I2C восстановлена");
}

/* ============================================================
 *  Подсветка
 * ============================================================ */
static void backlight_gpio_init(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << BSP_LCD_BK_LIGHT_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
    };
    gpio_config(&cfg);
    gpio_set_level(BSP_LCD_BK_LIGHT_GPIO, 0);
    ESP_LOGI(TAG, "Подсветка выключена до первого кадра");
}

void bsp_display_backlight(bool on)
{
    gpio_set_level(BSP_LCD_BK_LIGHT_GPIO, on ? 1 : 0);
    ESP_LOGD(TAG, "Подсветка: %s", on ? "вкл" : "выкл");
}

/* ============================================================
 *  RGB-панель
 * ============================================================ */
static esp_lcd_panel_handle_t panel_init(void)
{
    esp_lcd_panel_handle_t panel = NULL;

    esp_lcd_rgb_panel_config_t panel_cfg = {
        .data_width            = 16,
        .psram_trans_align     = 64,
        .clk_src               = LCD_CLK_SRC_DEFAULT,
        .pclk_gpio_num         = BSP_LCD_PCLK_GPIO,
        .vsync_gpio_num        = BSP_LCD_VSYNC_GPIO,
        .hsync_gpio_num        = BSP_LCD_HSYNC_GPIO,
        .de_gpio_num           = BSP_LCD_DE_GPIO,
        .data_gpio_nums        = BSP_LCD_DATA_GPIO_NUMS,
        .disp_gpio_num         = -1,
        .timings = {
            .pclk_hz             = BSP_LCD_PCLK_HZ,
            .h_res               = BSP_LCD_H_RES,
            .v_res               = BSP_LCD_V_RES,
            .hsync_pulse_width   = BSP_LCD_HSYNC_PW,
            .hsync_back_porch    = BSP_LCD_HSYNC_BP,
            .hsync_front_porch   = BSP_LCD_HSYNC_FP,
            .vsync_pulse_width   = BSP_LCD_VSYNC_PW,
            .vsync_back_porch    = BSP_LCD_VSYNC_BP,
            .vsync_front_porch   = BSP_LCD_VSYNC_FP,
            .flags = { .pclk_active_neg = BSP_LCD_PCLK_ACTIVE_NEG },
            },
            .flags.fb_in_psram         = true,
            // ОДИН фреймбуфер в PSRAM + bounce-буфер.
            //
            // Без bounce-буфера этот модуль не работает: LCD-DMA не успевает
            // читать 800×480×2 байта из PSRAM непрерывно (проверено — «рябь»
            // и чёрный экран). Bounce-ISR копирует строки фреймбуфера через
            // кэш во внутреннюю RAM, и данные всегда согласованы.
            //
            // Прыжки кадра лечились не «магией» таймингов, а двумя вещами:
            //   1) pclk = 15 МГц (как в рабочем crowpanel_SLS, см. bsp_pins.h);
            //   2) CONFIG_LCD_RGB_ISR_IRAM_SAFE=y — ISR EOF/VSYNC в IRAM, он
            //      не ждёт занятый кэш и успевает догружать bounce-буфер.
            // vfp оставлен 1, как в конфиге вендора для 7".
            .bounce_buffer_size_px     = BSP_LCD_USE_BOUNCE
                                         ? (BSP_LCD_H_RES * CONFIG_BSP_LCD_BOUNCE_LINES)
                                         : 0,
        };

    esp_err_t ret = esp_lcd_new_rgb_panel(&panel_cfg, &panel);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_rgb_panel: %s", esp_err_to_name(ret));
        return NULL;
    }

    ret = esp_lcd_panel_reset(panel);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "panel_reset: %s", esp_err_to_name(ret));
        return NULL;
    }

    ret = esp_lcd_panel_init(panel);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "panel_init: %s", esp_err_to_name(ret));
        return NULL;
    }

#if CONFIG_BSP_LCD_FLIP_180
    // 180° = отражение по обеим осям, делает сама RGB-панель
    ret = esp_lcd_panel_mirror(panel, true, true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "mirror(180): %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Изображение повёрнуто на 180°");
    }
#endif

    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_LOGI(TAG, "RGB-панель инициализирована: %s, %dx%d",
             BSP_LCD_NAME, BSP_LCD_H_RES, BSP_LCD_V_RES);
    return panel;
}

/* ============================================================
 *  Тач GT911
 * ============================================================ */
static esp_lcd_touch_handle_t touch_init(i2c_master_bus_handle_t i2c_bus, int rst_pin)
{
    if (i2c_bus == NULL) {
        ESP_LOGW(TAG, "Шина I2C не создана — тач отключён");
        return NULL;
    }

    if (rst_pin >= 0) {
        gpio_config_t rst_cfg = {
            .pin_bit_mask = 1ULL << rst_pin,
            .mode         = GPIO_MODE_OUTPUT,
        };
        gpio_config(&rst_cfg);
        gpio_set_level(rst_pin, 0);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_set_level(rst_pin, 1);
        vTaskDelay(pdMS_TO_TICKS(50));
        ESP_LOGI(TAG, "GT911: аппаратный сброс (GPIO %d)", rst_pin);
    } else {
        ESP_LOGI(TAG, "GT911: пин RST не задан, сброс программный");
    }

    const uint8_t addrs[] = { BSP_TOUCH_ADDR_0, BSP_TOUCH_ADDR_1 };
    for (size_t i = 0; i < sizeof(addrs) / sizeof(addrs[0]); i++) {
        uint8_t addr = addrs[i];

        // Безопасный проб: если устройства нет, шина не подвисает
        if (i2c_master_probe(i2c_bus, addr, 100) != ESP_OK) {
            ESP_LOGD(TAG, "GT911 нет по адресу 0x%02X", addr);
            continue;
        }

        // Сброс контроллера I2C после проба, иначе panel_io_i2c может зависнуть
        i2c_master_bus_reset(i2c_bus);
        vTaskDelay(pdMS_TO_TICKS(10));

        esp_lcd_touch_config_t tp_cfg = {
            .x_max        = BSP_LCD_H_RES,
            .y_max        = BSP_LCD_V_RES,
            .rst_gpio_num = rst_pin,
            .int_gpio_num = BSP_TOUCH_INT_GPIO,
            .levels       = { .reset = 0, .interrupt = 0 },
        };
        esp_lcd_panel_io_i2c_config_t tp_io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
        tp_io_cfg.dev_addr     = addr;
        tp_io_cfg.scl_speed_hz = BSP_TOUCH_I2C_HZ;

        esp_lcd_panel_io_handle_t io_handle = NULL;
        esp_err_t ret = esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_cfg, &io_handle);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "panel_io_i2c (0x%02X): %s", addr, esp_err_to_name(ret));
            continue;
        }

        esp_lcd_touch_handle_t touch = NULL;
        ret = esp_lcd_touch_new_i2c_gt911(io_handle, &tp_cfg, &touch);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "GT911 готов (адрес 0x%02X)", addr);
            return touch;
        }

        ESP_LOGW(TAG, "GT911 init (0x%02X): %s", addr, esp_err_to_name(ret));
        esp_lcd_panel_io_del(io_handle);
    }

    ESP_LOGE(TAG, "GT911 не найден — тач отключён");
    return NULL;
}

/* ============================================================
 *  Порт LVGL
 * ============================================================ */
// LOCAL PATCH в esp_lcd_panel_rgb.c: счётчик перезапусков передачи (underrun).
extern uint32_t esp_lcd_rgb_panel_get_restart_count(void);

static void lv_tick_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(BSP_LVGL_TICK_MS);

#if BSP_DIAG_RESTART_LOG
    // Раз в 2 с (тик 5 мс) печатаем, сколько раз драйвер перезапустил передачу.
    static uint32_t ticks;
    static uint32_t prev;
    if (++ticks >= 400) {
        ticks = 0;
        uint32_t now = esp_lcd_rgb_panel_get_restart_count();
        ESP_LOGI(TAG, "DIAG: рестартов передачи за 2 с: %u (всего %u)",
                 (unsigned)(now - prev), (unsigned)now);
        prev = now;
    }
#endif
}

/*
 * LVGL 9, PARTIAL-режим: px_map — готовый кусок картинки (area) в draw-буфере
 * LVGL во внутренней RAM. Его ОБЯЗАТЕЛЬНО нужно перенести в фреймбуфер
 * панели вызовом esp_lcd_panel_draw_bitmap() — драйвер скопирует строки в
 * PSRAM-фреймбуфер, откуда их читает bounce-ISR.
 *
 * Если этот вызов забыть, LVGL всё рисует, flush-логи идут, но фреймбуфер
 * остаётся нулевым — снаружи это ровный чёрный экран при горящей подсветке.
 */
static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
#if BSP_DIAG_FLUSH_LOG
    // Диагностика: при простое экран не должен перерисовываться вообще.
    // Если этот лог идёт постоянно — печатаются координаты «виновной» области.
    static uint32_t s_flush_log_tick;
    if (lv_tick_elaps(s_flush_log_tick) >= 500) {
        s_flush_log_tick = lv_tick_get();
        ESP_LOGI(TAG, "flush %d,%d..%d,%d (%dx%d)",
                 (int)area->x1, (int)area->y1, (int)area->x2, (int)area->y2,
                 (int)(area->x2 - area->x1 + 1), (int)(area->y2 - area->y1 + 1));
    }
#endif

    /*
     * 1) Копирование отрисованной полосы в фреймбуфер панели.
     *    Координаты для esp_lcd_panel_draw_bitmap — «x2/y2 + 1» (эксклюзивно).
     */
    if (s_panel != NULL) {
        esp_lcd_panel_draw_bitmap(s_panel, area->x1, area->y1,
                                  area->x2 + 1, area->y2 + 1, px_map);
    }

    /*
     * 2) msync фреймбуфера — НЕ нужен в bounce-режиме.
     *
     * Драйвер сам вызывает esp_cache_msync только когда bounce-буфера нет
     * (см. esp_lcd_panel_rgb.c, "if (!rgb_panel->bb_size && fb_behind_cache)").
     * В bounce-режиме он читает фреймбуфер обычным memcpy через кэш, а кэш
     * когерентен для CPU и ISR. Дополнительный msync 51 КБ на каждую полосу
     * создавал лишний трафик PSRAM и сбивал догрузку bounce-буфера — отсюда
     * периодические сдвиги кадра.
     */
#if BSP_FB_MSYNC
    if (s_fb != NULL) {
        const size_t stride = (size_t)BSP_LCD_H_RES * BSP_LCD_BYTES_PER_PIXEL;
        uint8_t *band = (uint8_t *)s_fb + (size_t)area->y1 * stride;
        const size_t band_bytes = (size_t)(area->y2 - area->y1 + 1) * stride;
        esp_cache_msync(band, band_bytes,
                        ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    }
#endif

    lv_display_flush_ready(disp);
}

static void lvgl_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;

    if (s_touch == NULL) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    esp_lcd_touch_point_data_t pt;
    uint8_t cnt = 0;
    esp_lcd_touch_read_data(s_touch);

    if (esp_lcd_touch_get_data(s_touch, &pt, &cnt, 1) == ESP_OK && cnt > 0) {
#if CONFIG_BSP_LCD_FLIP_180
        int32_t tx = (int32_t)BSP_LCD_H_RES - 1 - (int32_t)pt.x;
        int32_t ty = (int32_t)BSP_LCD_V_RES - 1 - (int32_t)pt.y;
        data->point.x = (tx < 0) ? 0 : (tx > BSP_LCD_H_RES - 1 ? BSP_LCD_H_RES - 1 : tx);
        data->point.y = (ty < 0) ? 0 : (ty > BSP_LCD_V_RES - 1 ? BSP_LCD_V_RES - 1 : ty);
#else
        data->point.x = pt.x;
        data->point.y = pt.y;
#endif
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void bsp_log_scrolled(lv_obj_t *obj, int depth);

/*
 * Анти-скролл для панели оператора.
 *
 * EEZ Studio создаёт экраны и контейнеры динамически, заново — поэтому
 * однократный bsp_ui_lock_tab_scrolling() при старте не покрывает новые
 * объекты. Индев LVGL выбирает объект для перетаскивания по флагу
 * LV_OBJ_FLAG_SCROLLABLE, и любое движение пальца «утаскивает» страницу
 * на десятки-сотни пикселей в любую сторону (наблюдали уход на пол-экрана
 * вверх/вниз и влево/вправо после касания).
 *
 * Здесь каждый объект дерева проверяется постоянно: флаги снимаются,
 * а накопленный скролл принудительно возвращается в 0.
 */
#if BSP_ANTI_SCROLL
static void bsp_force_no_scroll(lv_obj_t *obj, int depth)
{
    if (obj == NULL || depth > 6) return;

    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLL_ELASTIC);

    int32_t sx = lv_obj_get_scroll_x(obj);
    int32_t sy = lv_obj_get_scroll_y(obj);
    if (sx != 0 || sy != 0) {
        lv_obj_scroll_to(obj, 0, 0, LV_ANIM_OFF);
        ESP_LOGW(TAG, "ANTI-SCROLL: d%d (%dx%d) был %d,%d -> 0,0",
                 depth, (int)lv_obj_get_width(obj), (int)lv_obj_get_height(obj),
                 (int)sx, (int)sy);
    }

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        bsp_force_no_scroll(lv_obj_get_child(obj, i), depth + 1);
    }
}
#endif // BSP_ANTI_SCROLL

static void lvgl_task(void *arg)
{
    (void)arg;
    uint32_t diag_tick = lv_tick_get();
    uint32_t scroll_tick = lv_tick_get();

    while (1) {
        if (bsp_display_lock(UINT32_MAX)) {
            lv_timer_handler();
            if (s_ui_tick_cb) s_ui_tick_cb();

#if BSP_ANTI_SCROLL
            // Постоянный анти-скролл: раз в 50 мс обходим дерево активного экрана.
            if (lv_tick_elaps(scroll_tick) >= 50) {
                scroll_tick = lv_tick_get();
                lv_obj_t *scr_act = lv_display_get_screen_active(lv_display_get_default());
                if (scr_act) bsp_force_no_scroll(scr_act, 0);
            }
#else
            (void)scroll_tick;
#endif

            // Диагностика: кто и куда прокручен на активном экране
            if (lv_tick_elaps(diag_tick) >= 1000) {
                diag_tick = lv_tick_get();
                lv_obj_t *scr = lv_display_get_screen_active(lv_display_get_default());
                if (scr && BSP_DIAG_FLUSH_LOG) {
                    ESP_LOGI(TAG, "scr scrollable=%d",
                             (int)lv_obj_has_flag(scr, LV_OBJ_FLAG_SCROLLABLE));
                    bsp_log_scrolled(scr, 0);
                }
            }
            bsp_display_unlock();
        }
        vTaskDelay(pdMS_TO_TICKS(BSP_LVGL_TASK_PERIOD_MS));
    }
}

/*
 * Создание UI и первый кадр выносятся в отдельную задачу.
 *
 * Стек задачи app_main в ESP-IDF — CONFIG_ESP_MAIN_TASK_STACK_SIZE (3584 Б
 * по умолчанию). Экспорт EEZ Studio (eez_flow_init -> create_screens ->
 * lv_obj_create + тема по умолчанию) при -Og в такой стек не влезает:
 * получаем "stack overflow in task main" сразу после инициализации тача.
 * Поэтому ui_init() и lv_refr_now() выполняются здесь, со стеком
 * CONFIG_BSP_LVGL_TASK_STACK, а задача main ждёт завершения по семафору.
 */
typedef struct {
    bsp_ui_init_cb_t  cb;
    SemaphoreHandle_t done;
} bsp_ui_init_job_t;

/*
 * Запрет «пальцевого» скролла у Tabview.
 *
 * LVGL переключает вкладки программным скроллом контента
 * (lv_tabview_set_active -> lv_obj_scroll_to_x), и при этом контейнер
 * помечен LV_OBJ_FLAG_SCROLLABLE. Из-за этого любое касание страницы
 * тянет её пальцем (был зафиксирован скролл в -16 px), а потом контейнер
 * плавно возвращается — визуально это «картинка дёргается во все стороны
 * и успокаивается».
 *
 * lv_obj_scroll_by() флаг SCROLLABLE НЕ проверяет (проверено по исходникам
 * LVGL 9.5), а индев именно по нему выбирает объект для перетаскивания.
 * Поэтому: снимаем флаг у контента и таб-бара Tabview — пальцем не тянется,
 * а переключение вкладок по нажатию работает как раньше.
 */
static void bsp_ui_lock_tab_scrolling(lv_obj_t *obj, int depth)
{
    if (obj == NULL || depth > 8) return;

    lv_obj_t *parent = lv_obj_get_parent(obj);
#if LV_USE_TABVIEW
    if (parent != NULL && lv_obj_check_type(parent, &lv_tabview_class)) {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
    }
#endif

    // Резинка и снап придают «прыгучесть» — для панели оператора не нужны
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_snap_x(obj, LV_SCROLL_SNAP_NONE);
    lv_obj_set_scroll_snap_y(obj, LV_SCROLL_SNAP_NONE);

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        bsp_ui_lock_tab_scrolling(lv_obj_get_child(obj, i), depth + 1);
    }
}

/*
 * Диагностика прокрутки: печатаем объекты дерева, у которых скролл != 0,
 * чтобы видеть любые «уехавшие» контейнеры.
 */
static void bsp_log_scrolled(lv_obj_t *obj, int depth)
{
    if (obj == NULL || depth > 3) return;

    int32_t sx = lv_obj_get_scroll_x(obj);
    int32_t sy = lv_obj_get_scroll_y(obj);
    if (sx != 0 || sy != 0) {
        ESP_LOGD(TAG, "  scroll d%d %p (%dx%d): %d,%d", depth, (void *)obj,
                 (int)lv_obj_get_width(obj), (int)lv_obj_get_height(obj),
                 (int)sx, (int)sy);
    }

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        bsp_log_scrolled(lv_obj_get_child(obj, i), depth + 1);
    }
}

static void ui_init_task(void *arg)
{
    bsp_ui_init_job_t *job = (bsp_ui_init_job_t *)arg;

    bsp_display_lock(UINT32_MAX);
    if (job->cb) job->cb();

    // Экран нельзя «тащить» пальцем: сбрасываем и запрещаем прокрутку экрана.
    lv_obj_t *scr = lv_display_get_screen_active(lv_display_get_default());
    if (scr != NULL) {
        ESP_LOGI(TAG, "Экран %dx%d, скролл %d,%d",
                 (int)lv_obj_get_width(scr), (int)lv_obj_get_height(scr),
                 (int)lv_obj_get_scroll_x(scr), (int)lv_obj_get_scroll_y(scr));
        lv_obj_scroll_to(scr, 0, 0, LV_ANIM_OFF);
        lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
        bsp_ui_lock_tab_scrolling(scr, 0);
    }

    lv_refr_now(s_disp);
    bsp_display_unlock();

    xSemaphoreGive(job->done);
    vTaskDelete(NULL);
}

bool bsp_display_lock(uint32_t timeout_ms)
{
    if (s_lvgl_mutex == NULL) return true;

    TickType_t ticks = (timeout_ms == UINT32_MAX)
                           ? portMAX_DELAY
                           : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lvgl_mutex, ticks) == pdTRUE;
}

void bsp_display_unlock(void)
{
    if (s_lvgl_mutex) xSemaphoreGiveRecursive(s_lvgl_mutex);
}

esp_err_t bsp_i2c_get_bus_handle(void **bus_handle)
{
    if (bus_handle == NULL || s_i2c_bus == NULL) return ESP_ERR_INVALID_STATE;
    *bus_handle = s_i2c_bus;
    return ESP_OK;
}

esp_err_t bsp_display_get_panel(void **panel_handle)
{
    if (panel_handle == NULL || s_panel == NULL) return ESP_ERR_INVALID_STATE;
    *panel_handle = s_panel;
    return ESP_OK;
}

void bsp_display_set_ui_tick(bsp_ui_init_cb_t ui_tick_cb)
{
    s_ui_tick_cb = ui_tick_cb;
}

/* ============================================================
 *  Публичный запуск
 * ============================================================ */
lv_display_t *bsp_display_start(const bsp_display_cfg_t *cfg,
                                bsp_ui_init_cb_t ui_init_cb)
{
    if (cfg == NULL) return NULL;

    s_lvgl_mutex = xSemaphoreCreateRecursiveMutex();

    // Даём питанию и панели выйти на режим: иначе на экране артефакты
    ESP_LOGI(TAG, "Пауза старта %d мс", CONFIG_BSP_LCD_STARTUP_DELAY_MS);
    vTaskDelay(pdMS_TO_TICKS(CONFIG_BSP_LCD_STARTUP_DELAY_MS));

    backlight_gpio_init();

    s_panel = panel_init();
    if (s_panel == NULL) return NULL;

    if (esp_lcd_rgb_panel_get_frame_buffer(s_panel, 1, &s_fb) != ESP_OK ||
        s_fb == NULL) {
        ESP_LOGE(TAG, "Не удалось получить фреймбуфер панели");
        return NULL;
    }

    i2c_bus_recovery(cfg->i2c_sda, cfg->i2c_scl);

    i2c_master_bus_config_t i2c_cfg = {
        .clk_source                = I2C_CLK_SRC_DEFAULT,
        .i2c_port                  = I2C_NUM_0,
        .scl_io_num                = cfg->i2c_scl,
        .sda_io_num                = cfg->i2c_sda,
        .glitch_ignore_cnt         = 7,
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&i2c_cfg, &s_i2c_bus) == ESP_OK) {
        s_touch = touch_init(s_i2c_bus, cfg->touch_rst);
        if (s_touch == NULL) ESP_LOGW(TAG, "Работа без тача");
    } else {
        s_i2c_bus = NULL;
        ESP_LOGW(TAG, "Шина I2C не создана — работа без тача");
    }

    lv_init();

    // LVGL 9: дисплей создаётся одной функцией, буферы передаются отдельно.
    s_disp = lv_display_create(BSP_LCD_H_RES, BSP_LCD_V_RES);
    if (s_disp == NULL) {
        ESP_LOGE(TAG, "Не удалось создать дисплей LVGL");
        return NULL;
    }
    lv_display_set_flush_cb(s_disp, lvgl_flush_cb);

    /*
     * PARTIAL + два draw-буфера по BSP_LVGL_DRAW_LINES строк во ВНУТРЕННЕЙ RAM.
     *
     * Во время отрисовки LVGL нагружает только внутреннюю RAM: в PSRAM он
     * пишет лишь короткими полосами при flush. Это важно, потому что
     * фреймбуфер живёт в PSRAM и его постоянно читает bounce-ISR.
     * Вариант DIRECT (LVGL рисует прямо в PSRAM-фреймбуфер) давал при активной
     * перерисовке (перетаскивание слайдера) голодание ISR и сдвиг кадра.
     *
     * Размер буфера считаем по ФОРМАТУ ПИКСЕЛЕЙ дисплея (RGB565 = 2 байта),
     * а не через sizeof(lv_color_t): в LVGL 9 lv_color_t — rgb888 (3 байта).
     */
    const lv_color_format_t cf = lv_display_get_color_format(s_disp);
    const size_t fb_stride = lv_draw_buf_width_to_stride(BSP_LCD_H_RES, cf);

    // Пробуем буферы от большего к меньшему: чем меньше полоса, тем меньше
    // пиковая запись в PSRAM при flush (ISR успевает догрузить bounce-буфер).
    static const uint32_t draw_lines_try[] = { BSP_LVGL_DRAW_LINES, 24, 16, 10, 8 };
    lv_color_t *buf1 = NULL;
    lv_color_t *buf2 = NULL;
    size_t draw_buf_bytes = 0;
    uint32_t draw_lines = 0;

    for (size_t i = 0; i < sizeof(draw_lines_try) / sizeof(draw_lines_try[0]); i++) {
        const size_t bytes = fb_stride * draw_lines_try[i];
        buf1 = heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        buf2 = heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (buf1 != NULL && buf2 != NULL) {
            draw_buf_bytes = bytes;
            draw_lines = draw_lines_try[i];
            break;
        }
        if (buf1) { heap_caps_free(buf1); buf1 = NULL; }
        if (buf2) { heap_caps_free(buf2); buf2 = NULL; }
    }

    if (buf1 == NULL || buf2 == NULL) {
        ESP_LOGE(TAG, "Не хватило внутренней RAM на draw-буферы (свободно %u КБ)",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        return NULL;
    }

    lv_display_set_buffers(s_disp, buf1, buf2, draw_buf_bytes,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    ESP_LOGI(TAG, "LVGL: PARTIAL, 2 draw-буфера во внутр. RAM по %u строк "
             "(%u КБ, stride %u Б, %u бит/пиксель), bounce %s (%u строк), "
             "свободно внутр. RAM %u КБ",
             (unsigned)draw_lines, (unsigned)(draw_buf_bytes / 1024),
             (unsigned)fb_stride, (unsigned)fb_stride * 8 / BSP_LCD_H_RES,
             BSP_LCD_USE_BOUNCE ? "вкл" : "выкл",
             (unsigned)(BSP_LCD_USE_BOUNCE ? CONFIG_BSP_LCD_BOUNCE_LINES : 0),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));

    const esp_timer_create_args_t tick_args = {
        .callback = lv_tick_cb,
        .name     = "lv_tick",
    };
    esp_timer_handle_t tick_timer = NULL;
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(tick_timer,
                                             BSP_LVGL_TICK_MS * 1000ULL));

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, lvgl_touch_read_cb);

    // Интерфейс создаётся до первого кадра и до включения подсветки.
    // Делается в отдельной задаче с большим стеком (см. ui_init_task).
    static bsp_ui_init_job_t ui_job;
    ui_job.cb   = ui_init_cb;
    ui_job.done = xSemaphoreCreateBinary();

    if (ui_init_cb != NULL && ui_job.done != NULL &&
        xTaskCreatePinnedToCore(ui_init_task, "ui_init",
                                CONFIG_BSP_LVGL_TASK_STACK, &ui_job,
                                CONFIG_BSP_LVGL_TASK_PRIO, NULL,
                                CONFIG_BSP_LVGL_TASK_CORE) == pdPASS) {
        xSemaphoreTake(ui_job.done, portMAX_DELAY);
    } else {
        // Резерв: без отдельной задачи (стек main может не хватить!)
        ESP_LOGW(TAG, "UI создаётся в задаче main — возможен stack overflow");
        bsp_display_lock(UINT32_MAX);
        if (ui_init_cb) ui_init_cb();
        lv_refr_now(s_disp);
        bsp_display_unlock();
    }
    if (ui_job.done) {
        vSemaphoreDelete(ui_job.done);
        ui_job.done = NULL;
    }

    // Первый кадр уже с интерфейсом, и только потом подсветка
    vTaskDelay(pdMS_TO_TICKS(CONFIG_BSP_LCD_BACKLIGHT_DELAY_MS));
    bsp_display_backlight(true);

    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    ESP_LOGI(TAG, "Пул LVGL: занято %u%%, свободно %u Б",
             (unsigned)mon.used_pct, (unsigned)mon.free_size);

    xTaskCreatePinnedToCore(lvgl_task, "lvgl",
                            CONFIG_BSP_LVGL_TASK_STACK, NULL,
                            CONFIG_BSP_LVGL_TASK_PRIO, NULL,
                            CONFIG_BSP_LVGL_TASK_CORE);

    ESP_LOGI(TAG, "Дисплей запущен");
    return s_disp;
}
