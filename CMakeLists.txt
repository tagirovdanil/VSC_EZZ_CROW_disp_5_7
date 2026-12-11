# Проект: GIDRO_KONTR_UI
# (CrowPanel 7" ESP32-S3 + UI из EEZ Studio; BSP-часть перенесена из
#  проверенного проекта VSC_EZZ_CROW_disp_5_7 — см. README, раздел «ЭТАЛОН»)
# Панель CrowPanel (ESP32-S3, RGB 800x480, тач GT911) + UI из EEZ Studio.
cmake_minimum_required(VERSION 3.16)

# ============================================================
#  Список исходников UI (экспорт EEZ Studio) собирается ЗДЕСЬ.
#
#  В components/CMakeLists.txt GLOB с CONFIGURE_DEPENDS использовать
#  нельзя: ESP-IDF подключает компонентные CMakeLists.txt в script-режиме,
#  и CMake падает с "CONFIGURE_DEPENDS is invalid for script and find
#  package modes". А без CONFIGURE_DEPENDS новые .c-файлы после экспорта
#  из EEZ не замечаются: idf.py build не перезапускает configure и
#  собирает старый набор файлов.
#
#  Корневой CMakeLists.txt исполняется в обычном project-режиме, поэтому
#  glob здесь работает корректно: как только в components/ui меняется
#  набор .c-файлов, ninja сам перезапускает configure. Итог — достаточно
#  нажать «гаечный ключ» (Build) в VS Code, без ручного idf.py reconfigure.
# ============================================================
set(UI_COMPONENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/components/ui")
# EEZ Studio экспортирует и C (ui.c, screens.c, images.c, styles.c),
# и C++ (eez-flow.cpp) — поэтому в список обязаны попадать оба типа файлов.
file(GLOB_RECURSE EEZ_UI_SOURCES CONFIGURE_DEPENDS
    "${UI_COMPONENT_DIR}/*.c"
    "${UI_COMPONENT_DIR}/*.cpp"
)

# ОБЯЗАТЕЛЬНО до include(project.cmake) / project(): тогда CMake гарантированно
# создаёт build/compile_commands.json. Без этого файла C/C++ IntelliSense в
# VS Code не знает include-путей и ругается «не удаётся открыть string.h»,
# stdbool.h, lv_conf.h — при том что сборка проходит нормально.
# Путь к файлу прописан в .vscode/settings.json:
#   "C_Cpp.default.compileCommands": "${workspaceFolder}/build/compile_commands.json"
# После удаления каталога build (fullclean) файл появляется снова только после
# первой сборки, а IntelliSense нужно перезапустить:
#   Ctrl+Shift+P → "C/C++: Reset IntelliSense Database".
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(GIDRO_KONTR_UI)
