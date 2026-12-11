/*
 * Совместимость с кодом, сгенерированным EEZ Studio.
 *
 * EEZ подключает LVGL как <lvgl/lvgl.h> (и <lvgl/src/lvgl_private.h>),
 * а ESP-IDF-компонент lvgl добавляет в include path свой КОРЕНЬ, поэтому
 * правильный путь там — <lvgl.h>. Этот каталог (components/ui/compat)
 * добавлен в INCLUDE_DIRS компонента ui, и шим перенаправляет имя.
 */
#ifndef EEZ_COMPAT_LVGL_LVGL_H
#define EEZ_COMPAT_LVGL_LVGL_H

#include <lvgl.h>

/*
 * Сгенерированные EEZ заголовки описывают ext_img_desc_t через lv_img_dsc_t
 * (имя из LVGL v8). В LVGL 9.5 такие псевдонимы лежат в lv_api_map_v8.h,
 * но подключаются только при включённой опции совместимости, поэтому
 * подключаем их явно. Для типов это безопасно: повторный typedef того же
 * типа разрешён и в C11+, и в C++.
 */
#include <lv_api_map_v8.h>

#endif /* EEZ_COMPAT_LVGL_LVGL_H */
