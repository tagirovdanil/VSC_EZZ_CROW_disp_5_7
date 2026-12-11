#pragma once

#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================
//  Распиновка и тайминги RGB-панелей CrowPanel (ESP32-S3)
//  Модель выбирается в menuconfig: CrowPanel SLS (BSP) ->
//  "Модель дисплея". Код драйвера от этого не зависит.
// ============================================================

#define BSP_LCD_H_RES   800
#define BSP_LCD_V_RES   480

#if defined(CONFIG_BSP_LCD_PANEL_7INCH)

// ------------------- 7" EK9716BD3 / EK73002ACGB -------------------
// 10 МГц: минимальная нагрузка на чтение фреймбуфера из PSRAM (768 КБ на
// кадр) — у bounce-ISR максимальный запас времени на догрузку чанка.
// Кадр панели при этом ~20.5 Гц.
#define BSP_LCD_PCLK_HZ        (10 * 1000 * 1000)
#define BSP_LCD_BK_LIGHT_GPIO  2
#define BSP_LCD_PCLK_GPIO      0
#define BSP_LCD_VSYNC_GPIO     40
#define BSP_LCD_HSYNC_GPIO     39
#define BSP_LCD_DE_GPIO        41
#define BSP_LCD_DATA_GPIO_NUMS { 15, 7, 6, 5, 4, 9, 46, 3, 8, 16, 1, 14, 21, 47, 48, 45 }

#define BSP_LCD_HSYNC_PW       48
#define BSP_LCD_HSYNC_BP       40
#define BSP_LCD_HSYNC_FP       40
#define BSP_LCD_VSYNC_PW       31
#define BSP_LCD_VSYNC_BP       13
// vfp = 13 строк (а не 1): при рестарте DMA по VSYNC обработчик обязан
// успеть до начала активной области. С vfp = 1 окно составляет ~60 мкс,
// ISR не успевает — передача стартует с середины кадра, и картинка сдвигается
// на пол-экрана (особенно заметно при касании, когда идёт перерисовка).
// С 13 строками окно ~800 мкс при pclk 12 МГц.
#define BSP_LCD_VSYNC_FP       13
#define BSP_LCD_PCLK_ACTIVE_NEG true

#define BSP_LCD_NAME           "7\" EK9716BD3 / EK73002ACGB"

#elif defined(CONFIG_BSP_LCD_PANEL_5INCH)

// ------------------------- 5" ST7262 -----------------------------
#define BSP_LCD_PCLK_HZ        (16 * 1000 * 1000)
#define BSP_LCD_BK_LIGHT_GPIO  2
#define BSP_LCD_PCLK_GPIO      0
#define BSP_LCD_VSYNC_GPIO     41
#define BSP_LCD_HSYNC_GPIO     39
#define BSP_LCD_DE_GPIO        40
#define BSP_LCD_DATA_GPIO_NUMS { 8, 3, 46, 9, 1, 5, 6, 7, 15, 16, 4, 45, 48, 47, 21, 14 }

#define BSP_LCD_HSYNC_PW       4
#define BSP_LCD_HSYNC_BP       40
#define BSP_LCD_HSYNC_FP       40
#define BSP_LCD_VSYNC_PW       4
#define BSP_LCD_VSYNC_BP       32
#define BSP_LCD_VSYNC_FP       13
#define BSP_LCD_PCLK_ACTIVE_NEG true

#define BSP_LCD_NAME           "5\" ST7262"

#else
#error "Выберите модель дисплея: CONFIG_BSP_LCD_PANEL_5INCH или CONFIG_BSP_LCD_PANEL_7INCH"
#endif

// Пин прерывания тача: на CrowPanel не разведён
#define BSP_TOUCH_INT_GPIO     (-1)

// I2C-адреса GT911 (проверяются по очереди)
#define BSP_TOUCH_ADDR_0       0x5D
#define BSP_TOUCH_ADDR_1       0x14
#define BSP_TOUCH_I2C_HZ       100000

#ifdef __cplusplus
}
#endif
