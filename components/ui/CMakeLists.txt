# ============================================================
#  UI-компонент: сюда кладётся экспорт EEZ Studio.
#
#  EEZ Studio генерирует СМЕШАННЫЙ набор файлов:
#    * C   — ui.c, screens.c, images.c, styles.c;
#    * C++ — eez-flow.cpp (ядро eeZ-Framework: namespace, template,
#            ссылки, <new>, <string>, <chrono>).
#  Поэтому .cpp тоже обязан попадать в SRCS: без него линковщик не найдёт
#  eez_flow_init()/eez_flow_tick() и сборка упадёт на "undefined reference".
#
#  Пока в каталоге нет сгенерированных файлов, собирается заглушка
#  ui_placeholder.c (простой экран-приветствие). Как только EEZ положит
#  сюда свои файлы, заглушка автоматически перестаёт собираться.
#
#  ВАЖНО (1): список исходников формируется в КОРНЕВОМ CMakeLists.txt
#  (переменная EEZ_UI_SOURCES) — там glob работает с CONFIGURE_DEPENDS,
#  и новые файлы после экспорта EEZ подхватываются автоматически.
#  Здесь GLOB только как резерв, если корневой список не передан.
#
#  ВАЖНО (2): если EEZ Studio генерирует собственный CMakeLists.txt,
#  отключите эту опцию в настройках экспорта — иначе файл будет
#  перезаписан и сборка сломается.
#
#  ВАЖНО (3): каталог compat/ — шим для include-путей EEZ:
#  сгенерированный код подключает <lvgl/lvgl.h> и
#  <lvgl/src/lvgl_private.h>, а в ESP-IDF-компоненте lvgl доступны
#  <lvgl.h> и <lvgl_private.h>.
# ============================================================

if(NOT DEFINED EEZ_UI_SOURCES)
    file(GLOB_RECURSE EEZ_UI_SOURCES
        "${CMAKE_CURRENT_LIST_DIR}/*.c"
        "${CMAKE_CURRENT_LIST_DIR}/*.cpp"
    )
endif()

set(UI_SOURCES ${EEZ_UI_SOURCES})

# Заглушка не нужна, когда есть настоящий UI
list(FILTER UI_SOURCES EXCLUDE REGEX "ui_placeholder\\.c$")

if(NOT UI_SOURCES)
    set(UI_SOURCES "ui_placeholder.c")
endif()

idf_component_register(
    SRCS ${UI_SOURCES}
    INCLUDE_DIRS "." "compat"
    REQUIRES lvgl
)
