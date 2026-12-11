# eez/ — проект EEZ Studio

Сюда кладётся сам проект **`*.eez`** (и вспомогательные файлы EEZ: темы,
переводы, скрипты). В сборку ESP-IDF этот каталог не попадает — он нужен
только дизайнеру и хранится в репозитории, чтобы правки интерфейса были
воспроизводимы.

```
eez/
├── panel.eez          ← ваш проект EEZ Studio
└── README.md          ← этот файл
```

## Настройка проекта EEZ

**Project Settings → Build / Generated code:**

| Параметр | Значение |
|----------|----------|
| Target platform | **LVGL v9.5** |
| Language | **C** |
| Output directory | `../components/ui` (относительно папки `eez/`) |
| Generate CMakeLists.txt / Makefile | **выключено** |

> **Важно про язык.** Даже в режиме **C** EEZ Studio кладёт рядом
> `eez-flow.cpp` — это C++-ядро eeZ-Framework (`namespace`, шаблоны,
> placement new, `<string>`, `<chrono>`). Поэтому компонент `ui` собирает
> **и `.c`, и `.cpp`**: список исходников в
> [`../CMakeLists.txt`](../CMakeLists.txt) и
> [`../components/ui/CMakeLists.txt`](../components/ui/CMakeLists.txt)
> содержит оба расширения. Если убрать `*.cpp` из glob, сборка падает на
> `undefined reference to eez_flow_init / eez_flow_tick`.

> **Важно про include-пути.** Сгенерированный код подключает LVGL как
> `<lvgl/lvgl.h>` и `<lvgl/src/lvgl_private.h>`, а в ESP-IDF-компоненте
> lvgl эти файлы доступны как `<lvgl.h>` и `<lvgl_private.h>`.
> Мост — каталог [`../components/ui/compat`](../components/ui/compat):
> он добавлен в `INCLUDE_DIRS` компонента `ui`, содержит два тонких
> заголовка-перенаправления и не требует править экспорт EEZ вручную.
> Там же подключается `lv_api_map_v8.h` (в LVGL 9.5 он не включён
> по умолчанию), потому что сгенерированные заголовки описывают
> `ext_img_desc_t` через v8-имя `lv_img_dsc_t`.

Версия LVGL в прошивке — компонент `lvgl/lvgl` **9.5.0**
(см. [`../main/idf_component.yml`](../main/idf_component.yml)), это максимальная
версия в списке EEZ Studio. Порт в
[`../components/bsp/bsp_display.c`](../components/bsp/bsp_display.c) переписан
под API 9.x: `lv_display_create()`, `lv_display_set_buffers()`,
`lv_indev_create()`, `lv_display_flush_ready()`, `LV_INDEV_STATE_PRESSED`.

**Версия в EEZ и в прошивке должна совпадать по мажору.** Код, сгенерированный
под 9.x, не соберётся с LVGL 8.x и наоборот (в 9.x переименованы
`lv_img_dsc_t` → `lv_image_dsc_t`, `lv_obj_clear_flag` → `lv_obj_remove_flag`,
`lv_scr_load` → `lv_screen_load`, стили и индэвы работают через
`lv_display_t`/`lv_indev_t`, а не через `lv_disp_drv_t`/`lv_indev_drv_t`).

Проверено, что в сборке доступны все символы, которые использует
сгенерированный EEZ код: `lv_display_get_default()`,
`lv_display_set_theme()`, `lv_theme_default_init()`, `lv_palette_main()`,
`lv_image_dsc_t` + `LV_IMAGE_HEADER_MAGIC`, `lv_image_set_src()`,
`LV_FONT_DEFAULT`, а также тема по умолчанию, flex, grid, span и snapshot.

**Project Settings → General:** resolution `800 x 480`, цветность `16 bit`,
цвет фона — любой (перекроется экраном).

## Шрифты

Любой шрифт, где есть кириллица, задавайте с диапазоном
`0x0020-0x007F, 0x0400-0x04FF`. Иначе «МПа», «Давление» и прочий русский
текст отрисуется квадратиками — именно эта проблема была в проекте на
SquareLine Studio.

## Порядок работы

1. Правки в EEZ Studio → **Build → Generate Code**.
2. Сборка — любым из двух способов:
   * «гаечный ключ» расширения ESP-IDF (Build);
   * **`Ctrl+Shift+B`** (задача `ESP-IDF: build` из [`../.vscode/tasks.json`](../.vscode/tasks.json),
     она идёт через [`../build.bat`](../build.bat) и не зависит от состояния расширения).
3. Прошивка: кнопка Flash, `Ctrl+Shift+P → Tasks: Run Task → ESP-IDF: flash (COM6)`
   или [`../flash.bat`](../flash.bat).

Отдельные задачи (`Ctrl+Shift+P → Tasks: Run Task`): `ESP-IDF: flash (COM6)`,
`ESP-IDF: monitor (COM6)`, `ESP-IDF: flash + monitor (COM6)`,
`ESP-IDF: menuconfig (панель 5"/7", LVGL)`, `ESP-IDF: fullclean`.

Сгенерированные файлы лежат в [`../components/ui`](../components/ui) и
компилируются компонентом `ui`; заглушка `ui_placeholder.c` при этом
отключается автоматически.

Список `.c`/`.cpp`-файлов вычисляется в корневом [`../CMakeLists.txt`](../CMakeLists.txt)
с `CONFIGURE_DEPENDS`, поэтому новые файлы из экспорта подхватываются самим
`ninja` (он перезапускает CMake, когда набор файлов в `components/ui`
изменился). Ручной `idf.py reconfigure` не нужен.

## Версия ESP-IDF

Проект собирается **ESP-IDF 5.5.3** (`C:\esp\v5.5.3\esp-idf`, тулчейн из
`C:\Users\danik\.espressif`). Эта пара закреплена в
[`../.vscode/settings.json`](../.vscode/settings.json), чтобы «гаечный ключ»
собирал тем же окружением, что и [`../flash.bat`](../flash.bat).

ESP-IDF 6.0.1 для этого проекта не годится: сборка падает на внутренней
ошибке компилятора GCC 15.2 (`internal compiler error: Segmentation fault`
в `esp_lcd_panel_rgb.c`).

## Как расширение выбирает ESP-IDF (и почему падало «Python is missing»)

Расширение ESP-IDF 2.3.0 берёт список установок из EIM-файла, путь к которому
задаёт настройка `idf.eimIdfJsonPath`, по умолчанию
`C:\Espressif\tools\eim_idf.json`. Там у вас активной была установка **6.0.1**
с `IDF_TOOLS_PATH=C:\Espressif\tools` и чужим тулчейном — именно из-за неё
появлялись и «Required dependency Python is missing», и падения `ldgen`,
и `internal compiler error` (GCC 15.2).

Теперь проект использует **свой** список установок:

* [`.vscode/eim_idf.json`](../.vscode/eim_idf.json) — единственная запись:
  ESP-IDF 5.5.3, `idfToolsPath=C:\Users\danik\.espressif`,
  Python `python_env\idf5.5_py3.13_env`;
* [`../tools/idf553_activate.ps1`](../tools/idf553_activate.ps1) — скрипт
  активации, который расширение вызывает для получения переменных окружения
  (берёт их у штатного `export.bat`, поэтому тулчейн тот же, что у `build.bat`
  и `flash.bat`);
* в [`.vscode/settings.json`](../.vscode/settings.json) прописаны
  `idf.eimIdfJsonPath` и `idf.currentSetup`.

Причина ошибки «Required dependency Python is missing» была не в файлах,
а в **сохранённом снимке окружения** расширения: в workspace-state
(`state.vscdb`, ключ `espressif.esp-idf-extension`) лежал
`CURRENT_IDF_CONFIGURATION` с `IDF_PATH=C:\esp\v5.5.3\esp-idf`, но **без**
`IDF_PYTHON_ENV_PATH`. Расширение вычисляет путь к Python как
`IDF_PYTHON_ENV_PATH\Scripts\python.exe` — получалась пустая строка,
отсюда и «Python is missing» при Build и при открытии SDK Configuration
Editor.

Порядок восстановления:

1. `Ctrl+Shift+P → Developer: Reload Window` — расширение перечитывает
   снимок при старте (он уже исправлен скриптом
   [`../tools/_patch_ext_state.py`](../tools/_patch_ext_state.py), который
   берёт окружение у `tools/idf553_activate.ps1`).
2. Если сообщение осталось — `Ctrl+Shift+P →
   **ESP-IDF: Select current ESP-IDF version**` и выбрать **v5.5.3**.
   Это заставляет расширение пересчитать окружение через наш скрипт
   активации; в списке будет только 5.5.3.
3. Признак успеха: в статус-баре `ESP-IDF v5.5.3`, а в `Output → ESP-IDF` —
   строки `IDF_PATH=C:\esp\v5.5.3\esp-idf`,
   `IDF_PYTHON_ENV_PATH=C:\Users\danik\.espressif\python_env\idf5.5_py3.13_env`,
   `PYTHON=...\python_env\idf5.5_py3.13_env\Scripts\python.exe`.
4. Сборка, которая не зависит от расширения вообще: **`Ctrl+Shift+B`**
   (см. [`../build.bat`](../build.bat)); `sdkconfig` — через задачу
   `ESP-IDF: menuconfig` (`Ctrl+Shift+P → Tasks: Run Task`).
