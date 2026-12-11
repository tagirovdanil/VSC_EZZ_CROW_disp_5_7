/*
 * Заглушка интерфейса. Нужна только для того, чтобы «чистый» проект
 * собирался и на экране было видно, что панель и тач живы.
 *
 * При экспорте EEZ Studio этот файл перестаёт собираться автоматически
 * (см. CMakeLists.txt в этом каталоге) — удалять его вручную не нужно.
 *
 * Код написан под LVGL 9.x (9.5.0): экран загружается через
 * lv_screen_load(), разрешение берётся у дисплея через
 * lv_display_get_*_resolution().
 */

#include "ui.h"

#include "lvgl.h"

static lv_obj_t *s_touch_label = NULL;
static uint32_t  s_touch_count = 0;

static void screen_clicked_cb(lv_event_t *e)
{
    (void)e;

    if (s_touch_label) {
        lv_label_set_text_fmt(s_touch_label, "Касаний: %lu",
                              (unsigned long)++s_touch_count);
    }
}

void ui_init(void)
{
    lv_display_t *disp = lv_display_get_default();
    const int32_t h_res = lv_display_get_horizontal_resolution(disp);
    const int32_t v_res = lv_display_get_vertical_resolution(disp);

    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x101A24), LV_PART_MAIN);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, screen_clicked_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "VSC_EZZ_CROW_disp_5_7");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 60);

    lv_obj_t *sub = lv_label_create(scr);
    lv_label_set_text_fmt(sub,
                          "%ld x %ld\nUI ждёт экспорта из EEZ Studio\nLVGL 9.5.0",
                          (long)h_res, (long)v_res);
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(sub, lv_color_hex(0xB0BEC5), LV_PART_MAIN);
    lv_obj_align(sub, LV_ALIGN_CENTER, 0, -10);

    s_touch_label = lv_label_create(scr);
    lv_label_set_text(s_touch_label, "Коснитесь экрана");
    lv_obj_set_style_text_font(s_touch_label, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_touch_label, lv_color_hex(0x4CAF50), LV_PART_MAIN);
    lv_obj_align(s_touch_label, LV_ALIGN_BOTTOM_MID, 0, -60);

    s_touch_count = 0;
    lv_screen_load(scr);
}
