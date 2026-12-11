# VSC_EZZ_CROW_disp_5_7

Чистый каркас прошивки для панели **CrowPanel (ESP32‑S3, RGB 800×480, тач GT911)**.
Внутри — только «железо» (пины, RGB‑панель, тач, порт LVGL) и пустое место под
интерфейс, который генерирует **EEZ Studio**. Ничего от SquareLine Studio нет.

## Что есть в проекте

| Путь | Назначение |
|------|-----------|
| [`main/main.c`](main/main.c) | точка входа: поднять дисплей и вызвать `ui_init()` |
| [`components/bsp/`](components/bsp) | драйвер платы: RGB‑панель, подсветка, I²C, GT911, LVGL‑порт, мьютекс |
| [`components/bsp/include/bsp_pins.h`](components/bsp/include/bsp_pins.h) | распиновка и тайминги панелей 5″ (ST7262) и 7″ (EK9716/EK73002) |
| [`components/bsp/include/bsp_display.h`](components/bsp/include/bsp_display.h) | публичный API BSP |
| [`components/ui/`](components/ui) | сюда кладётся экспорт EEZ Studio; пока лежит заглушка `ui_init()` |
| [`eez/`](eez) | проект EEZ Studio (`.eez`) и памятка по настройке экспорта |

## Сборка

```bat
idf.py set-target esp32s3
idf.py build
idf.py -p COM6 flash monitor
```

или готовые скрипты [`flash.bat`](flash.bat) / [`monitor.bat`](monitor.bat)
(поправьте путь к ESP‑IDF и номер COM‑порта); все они идут через
[`build.bat`](build.bat), который сам активирует окружение ESP‑IDF 5.5.3.

## Сборка из VS Code и IntelliSense

Готовые задачи — в [`.vscode/tasks.json`](.vscode/tasks.json):

| Задача | Что делает |
|--------|-----------|
| `ESP-IDF: build` (Ctrl+Shift+B) | `idf.py build` в окружении 5.5.3 |
| `ESP-IDF: reconfigure` | `idf.py reconfigure` — быстро создаёт `build/compile_commands.json` |
| `ESP-IDF: flash (COM6)`, `flash + monitor` | прошивка / прошивка + монитор |
| `ESP-IDF: menuconfig` | выбор панели 5″/7″ и настроек LVGL |
| `ESP-IDF: fullclean` | удаляет каталог `build` |

**«Не удается открыть источник файл `string.h` / `stdbool.h` / `math.h` /
`lv_conf.h`».** Это диагностика *IntelliSense*, а не ошибка компилятора:
C/C++ берёт include‑пути из `build/compile_commands.json`
(`C_Cpp.default.compileCommands` в [`.vscode/settings.json`](.vscode/settings.json)).
Если каталог `build` удалён, файла нет — IntelliSense «слепнет», хотя
`idf.py build` при этом собирается нормально. Лечение:

1. `ESP-IDF: build` (Ctrl+Shift+B) **или** `ESP-IDF: reconfigure` — файл
   создаётся (в корневом [`CMakeLists.txt`](CMakeLists.txt:37) включён
   `CMAKE_EXPORT_COMPILE_COMMANDS` до `project()`);
2. `Ctrl+Shift+P` → **C/C++: Reset IntelliSense Database**;
3. если ошибки остались — `Developer: Reload Window`.

Кнопки расширения ESP‑IDF **Clean / Full Clean** при отсутствии `build/`
выдают предупреждение `There is no build directory to clean, exiting!` и
VS Code пишет «Build task failed» — это не сбой сборки, чистить просто нечего.

**`ERROR: HTTP request error Missing dependencies for SOCKS support.`**
Менеджер компонентов ESP‑IDF обращается в сеть за метаданными пакетов
(`components-file.espressif.com`), а на этой машине в реестре Windows включён
SOCKS‑прокси (`socks=127.0.0.1:10808`, `ProxyEnable=1`). Расширение ESP‑IDF
запускает сборку своим python (`C:\\Espressif\\tools\\python\\v5.5.3\\venv`),
в котором не было PySocks. Что сделано:

* в этот python установлен `pysocks`;
* в `.vscode/settings.json` добавлены `"no_proxy": "*"` / `"NO_PROXY": "*"`
  (`idf.customExtraVars`) — сборка идёт напрямую, минуя прокси
  (`components-file.espressif.com` отвечает прямо, HTTP 200);
* [`build.bat`](build.bat:14) очищает proxy‑переменные окружения перед вызовом
  `idf.py`.

## Выбор панели 5″ / 7″

`idf.py menuconfig` → **CrowPanel SLS (BSP)**:

* `Модель дисплея` — 5″ ST7262 (по умолчанию) или 7″ EK9716BD3/EK73002ACGB;
* `Повернуть изображение на 180 градусов`;
* паузы старта/подсветки, размер стека и параметры задачи LVGL.

Распиновка обеих панелей уже прописана, переключение — только пунктом меню,
код при этом не меняется.

## Как подключить UI из EEZ Studio

1. В EEZ Studio: **Project Settings → Build** → target **LVGL v9.5**, язык **C**,
   output-каталог — `<этот проект>/components/ui`.
2. Экспорт (**Build → Generate Code**).
3. `idf.py build` — заглушка `ui_placeholder.c` отключается автоматически
   (см. [`components/ui/CMakeLists.txt`](components/ui/CMakeLists.txt)).

Точки входа, которые ждёт прошивка — `void ui_init(void)` и `void ui_tick(void)`
из `ui.h`. `ui_init` вызывается BSP до первого кадра, `ui_tick` — периодически
в задаче LVGL (он же прокачивает `eez_flow_tick()`).

> Экспорт EEZ содержит и C, и C++ (`eez-flow.cpp`), поэтому компонент `ui`
> собирает оба расширения, а каталог `components/ui/compat` подменяет
> EEZ-овские include-пути `<lvgl/lvgl.h>` / `<lvgl/src/lvgl_private.h>`.
> Подробности — в [`components/ui/README.md`](components/ui/README.md) и [`eez/README.md`](eez/README.md).

## Схема инициализации

```
app_main()
  └─ bsp_display_start(cfg, ui_init)
       ├─ подсветка OFF
       ├─ RGB-панель (esp_lcd_new_rgb_panel, num_fbs=2, оба fb в PSRAM)
       ├─ I2C0 + GT911 (адреса 0x5D / 0x14, soft-reset при отсутствии RST)
       ├─ lv_init + LVGL DIRECT-режим (fb панели = draw-буферы) + indev + тик 5 мс
       ├─ задача ui_init (стек CONFIG_BSP_LVGL_TASK_STACK):
       │    ui_init() + первый кадр (lv_refr_now) под мьютексом
       ├─ подсветка ON
       └─ задача lv_timer_handler @ ядро 1
            └─ bsp_display_set_ui_tick(ui_tick) → ui_tick() каждый цикл
```

**Про стеки.** UI создаётся НЕ в задаче `main`: её стек в ESP-IDF всего
`CONFIG_ESP_MAIN_TASK_STACK_SIZE` (в проекте поднят до 8192 Б), а
`eez_flow_init()` + создание виджетов LVGL 9 при `-Og` в него не влезают —
симптом `***ERROR*** A stack overflow in task main` сразу после
инициализации тача. Поэтому `ui_init()` и первый кадр выполняются в
отдельной задаче с `CONFIG_BSP_LVGL_TASK_STACK` (16 КБ), а `main` ждёт её
по семафору. Если UI станет сложнее и снова упрётся в стек — увеличьте
`CrowPanel SLS (BSP) → Стек задачи LVGL`.

Из других задач LVGL трогать только так:

```c
if (bsp_display_lock(100)) {
    lv_label_set_text(lbl, "текст");
    bsp_display_unlock();
}
```


## Вывод на экран: один фреймбуфер + bounce + LVGL PARTIAL

Схема повторяет рабочий проект `crowpanel_SLS`
([`main/display_init.c`](C:/esp/projects/crowpanel_SLS/main/display_init.c:1519)):

* панель: `pclk = 15 МГц`, `fb_in_psram = true`, **один** фреймбуфер,
  `bounce_buffer_size_px = 800 × CONFIG_BSP_LCD_BOUNCE_LINES` (по умолчанию
  **10 строк** — проверено: на 20/40 строках bounce‑ISR не успевает
  скопировать чанк из PSRAM и картинка подёргивается);
* LVGL: **`LV_DISPLAY_RENDER_MODE_PARTIAL`** с двумя draw-буферами по 16 строк
  во **внутренней** RAM (если её мало — 24 / 16 / 10 / 8, подбирается
  автоматически). При отрисовке LVGL PSRAM не трогает, а в фреймбуфер пишет
  только короткими полосами при flush. Вариант `DIRECT` (LVGL рисует прямо в
  PSRAM-фреймбуфер) тоже пробовали: в покое он идеален, но при активной
  перерисовке (перетаскивание слайдера) запись в PSRAM не даёт bounce-ISR
  догружать буфер — картинка сдвигается. Поэтому оставлен `PARTIAL`;
* `flush_cb` **обязан вызывать `esp_lcd_panel_draw_bitmap()`** (без него экран
  ровно чёрный, хотя flush-логи идут), затем `lv_display_flush_ready()`.
  `esp_cache_msync` в bounce-режиме драйвер делает сам, дублировать не нужно.

Отдельно: `CONFIG_LCD_RGB_ISR_IRAM_SAFE=y` — без него ISR EOF/VSYNC ждёт
занятый кэш, bounce-буфер не успевает догружаться, и изображение «дёргается»
по вертикали на десятки пикселей. Уровень логов — INFO: `ESP_LOGD` в пути
отрисовки уходит в UART и сам вызывает подёргивания.

Почему так, а не «двойная буферизация + DIRECT», которую тоже пробовали:

* **bounce-буфер обязателен.** Если DMA панели читает фреймбуфер прямо из
  PSRAM, он конкурирует с CPU (LVGL пишет туда же): экран покрывается
  артефактами, отрисовка падает до ~145 мс на кадр (`sysmon`: `render 145ms`,
  `CPU 96%`). Bounce-ISR копирует строки фреймбуфера **через кэш** во
  внутреннюю RAM (данные всегда согласованы, `esp_cache_msync` не нужен),
  а DMA работает с быстрой внутренней памятью;
* **второй фреймбуфер + DIRECT на этой плате не заработал**: кадр стартовал
  не с начала фреймбуфера, и картинка «плясала» по вертикали на каждом
  обновлении (частота совпадала с `refr_cnt` в `sysmon`). Поэтому `num_fbs`
  оставлен равным 1;
* **PARTIAL, а не FULL**: FULL перерисовывает весь экран на каждое
  обновление — 145 мс на этой плате (≈6 FPS, CPU под 100 %). PARTIAL
  обновляет только изменившиеся полосы (4–10 мс).

Цена: при обновлении больших областей возможен разрыв кадра (единственный
фреймбуфер), зато статичная картинка стабильна.

Размер draw-буфера считается **по формату пикселей дисплея**
(`lv_draw_buf_width_to_stride()`), а не через `sizeof(lv_color_t)`: в LVGL 9
`lv_color_t` — rgb888-структура (3 байта), а пиксель RGB565 — 2 байта.
Ошибка здесь даёт неверный `data_size` у draw-буфера и «мусор» в кадре.

## Логи

В [`sdkconfig.defaults`](sdkconfig.defaults) уровень логов — **INFO**
(`CONFIG_LOG_DEFAULT_LEVEL_INFO=y`, `CONFIG_LOG_MAXIMUM_LEVEL=3`),
перф-монитор LVGL выключен. DEBUG-логи включать только для отладки и
обязательно выключать перед прошивкой: `ESP_LOGD` из пути отрисовки уходит
в UART на 115200 и **сам вызывает подёргивания кадра**.

---

## ЭТАЛОН: настройки вывода на экран — НЕ МЕНЯТЬ

Состояние, проверенное на железе (CrowPanel 7″, EK9716BD3/EK73002ACGB):
**картинка неподвижна, в покое и при перетаскивании слайдера смещений нет,
тач точен.** Каждый параметр ниже выстрадан экспериментом — прежде чем
«оптимизировать», прочтите таблицу «симптом → причина».

### 1. Тайминги панели — [`components/bsp/include/bsp_pins.h`](components/bsp/include/bsp_pins.h:21)

| Параметр | Значение | Почему именно так |
|---|---|---|
| `BSP_LCD_PCLK_HZ` | **10 МГц** | кадр ~20.5 Гц, минимальная нагрузка на чтение фреймбуфера из PSRAM — максимальный запас у bounce-ISR. На 12 и 15 МГц при перетаскивании слайдера картинка смещалась |
| `BSP_LCD_HSYNC_PW / BP / FP` | 48 / 40 / 40 | как у вендора |
| `BSP_LCD_VSYNC_PW / BP / FP` | 31 / 13 / **13** | **FP = 13 обязательно**: при рестарте DMA по VSYNC у ISR есть ~1.3 мс до активной области. С `FP = 1` окно ~80 мкс, рестарт попадает в сканирование → сдвиг на пол-экрана, особенно при касаниях |
| `BSP_LCD_PCLK_ACTIVE_NEG` | `true` | как у вендора |

### 2. Драйвер RGB — `sdkconfig` / `sdkconfig.defaults`

| Параметр | Значение | Почему |
|---|---|---|
| `CONFIG_BSP_LCD_BOUNCE_LINES` | **10** | чанк 16 КБ. На 20 и 40 строках ISR не успевает скопировать 32/64 КБ из PSRAM за время передачи чанка — подёргивания |
| `CONFIG_LCD_RGB_RESTART_IN_VSYNC` | **y** | без него фреймбуфер и кадр панели уходят по фазе: картинка «ползёт» и встаёт смещённой |
| `CONFIG_LCD_RGB_ISR_IRAM_SAFE` | **y** | ISR EOF/VSYNC в IRAM, не ждёт занятый кэш — убрало основную часть сдвигов |
| `CONFIG_LV_DEF_REFR_PERIOD` | 41 | период сборки кадра LVGL |
| `CONFIG_LOG_DEFAULT_LEVEL` | **Info** | DEBUG-логи в пути отрисовки вызывают подёргивания |
| `CONFIG_SPIRAM_MODE_OCT`, `CONFIG_SPIRAM_SPEED_80M` | y | PSRAM 8 МБ, 80 МГц |

### 3. BSP — [`components/bsp/bsp_display.c`](components/bsp/bsp_display.c:30)

| Макрос / решение | Значение | Почему |
|---|---|---|
| `BSP_LVGL_DRAW_LINES` | **8** | пиковая запись в PSRAM за один flush — 12.8 КБ; меньше полоса — меньше шансов, что ISR не успеет |
| `BSP_LCD_USE_BOUNCE` | **1** | без bounce LCD-DMA не тянет поток из PSRAM |
| `BSP_DIAG_FLUSH_LOG` | **0** | `ESP_LOGD` в `flush_cb` блокирует LVGL в момент обновления |
| `BSP_DIAG_RESTART_LOG` | **0** | лог в UART влияет на тайминги; включать только для диагностики |
| `BSP_ANTI_SCROLL` | **0** | постоянный обход дерева мешал обработке ввода — тач работал хуже |
| `BSP_FB_MSYNC` | **0** | в bounce-режиме кэш когерентен, msync только грузит PSRAM |
| Режим LVGL | **PARTIAL**, 2 буфера по 8 строк во внутренней RAM (fallback 24/16/10/8) | отрисовка не трогает PSRAM |
| `lvgl_flush_cb` | `esp_lcd_panel_draw_bitmap()` → `lv_display_flush_ready()` | **без `draw_bitmap` экран ровно чёрный**, хотя flush-логи идут |

### 4. Симптом → причина → лечение

| Симптом | Причина | Что делать |
|---|---|---|
| Чёрный экран, подсветка светится, `flush ...` в логах идёт | в `flush_cb` нет `esp_lcd_panel_draw_bitmap()` | вернуть вызов |
| «Рябь как на плохом ТВ», дёргание с частотой логов | `ESP_LOGD` в `flush_cb` или включён DEBUG | `BSP_DIAG_*=0`, уровень логов INFO |
| Подёргивание на 20–30 px | bounce 20/40 — слишком большой чанк для ISR | `CONFIG_BSP_LCD_BOUNCE_LINES = 10` |
| Сдвиг на пол-экрана после касания | рестарт DMA попал в активную область (`vfp` = 1) | `BSP_LCD_VSYNC_FP = 13` |
| Картинка «ползёт» по вертикали | выключен `CONFIG_LCD_RGB_RESTART_IN_VSYNC` | включить |
| Смещение при перетаскивании слайдера | pclk 12/15 МГц — мало запаса у ISR | `BSP_LCD_PCLK_HZ = 10 МГц` |
| «Марио»: картинка бежит вбок | нет синхронизации DMA с панелью | `RESTART_IN_VSYNC=y` + `ISR_IRAM_SAFE=y` |
| Тач «почти не работает», попадает не туда | принудительный анти-скролл / экран тянется пальцем | `BSP_ANTI_SCROLL = 0`, у экрана и контейнеров снят `LV_OBJ_FLAG_SCROLLABLE` |
| Картинка есть, но смещена и стоит | включён `DIRECT` | вернуть `PARTIAL` |

### 5. Что проверяли и почему отказались

* **`DIRECT` + два фреймбуфера панели (`num_fbs = 2`)** — в покое идеально
  (LVGL рисует прямо в фреймбуфер, копирования нет), но при активной
  перерисовке (слайдер) запись в PSRAM не даёт bounce-ISR догружать буфер:
  картинка смещается на пол-экрана. Оставлен `PARTIAL`.
* **bounce 20 и 40 строк** — подёргивания.
* **pclk 12 и 15 МГц** — сдвиги при перетаскивании.
* **`RESTART_IN_VSYNC = n`** — картинка «ползёт» и встаёт смещённой.
* **Принудительный анти-скролл каждые 50 мс** — ухудшает работу тача.
* **`esp_cache_msync` в `flush_cb`** — в bounce-режиме не нужен (драйвер читает
  фреймбуфер через когерентный кэш), только нагружает PSRAM.

### 6. Диагностика, если что-то снова «поехало»

1. Поставить `BSP_DIAG_RESTART_LOG 1` в [`bsp_display.c`](components/bsp/bsp_display.c:54)
   и посмотреть лог — печатается число перезапусков передачи за 2 с:
   * **норма** — примерно по одному на кадр (при pclk 10 МГц ≈ 41 за 2 с),
     картинка при этом стабильна;
   * **больше** — недобор кадра (ISR не успевает): уменьшать bounce, уменьшать
     pclk, проверять `ISR_IRAM_SAFE`;
   * **0** — нет синхронизации с панелью: включать `RESTART_IN_VSYNC`.
2. Убедиться, что `flush_cb` вызывает `draw_bitmap`.
3. Только после этого менять тайминги — **по одному параметру за прошивку**.

### 7. Локальный патч драйвера ESP-IDF

Файл `esp_lcd_panel_rgb.c` в `C:\esp\v5.5.3\esp-idf\components\esp_lcd\rgb\`:
при рестарте вместе сбрасываются `bounce_pos_px` и `bb_eof_count`, оба
bounce-буфера заполняются **до** `gdma_start` (нет гонки с EOF-ISR), недобор
считается с допуском `+2`, а `bb_eof_count` **не** обнуляется на VSYNC без
рестарта. Копии рядом: `.orig` (сток) и `.patched` (актуальная). Порядок
восстановления — [`CONFIG_COMPARE.md`](CONFIG_COMPARE.md:129).
**При обновлении ESP-IDF патч нужно наложить заново.**
