@echo off
rem Универсальный запуск idf.py в правильном окружении (ESP-IDF 5.5.3).
rem Используется задачами VS Code (.vscode/tasks.json) и вручную.
rem Примеры:
rem   build.bat build        — сборка
rem   build.bat flash        — прошивка (COM6 настраивается ниже)
rem   build.bat monitor      — монитор порта
rem   build.bat menuconfig   — конфигуратор (выбор 5"/7" панели)
rem   build.bat fullclean    — полная очистка build/

call C:\esp\v5.5.3\esp-idf\export.bat
cd /d "%~dp0"

rem ---------------------------------------------------------------
rem  Менеджер компонентов ESP-IDF обращается в сеть за метаданными
rem  пакетов. В системе включён SOCKS-прокси (реестр Windows,
rem  ProxyEnable=1, socks=127.0.0.1:10808), и python без PySocks
rem  падает с "Missing dependencies for SOCKS support."
rem  Для сборки прокси не нужен: components-file.espressif.com
rem  отвечает напрямую (проверено, HTTP 200), поэтому отключаем его
rem  только в этом окне терминала.
rem ---------------------------------------------------------------
set "HTTP_PROXY="
set "HTTPS_PROXY="
set "ALL_PROXY="
set "http_proxy="
set "https_proxy="
set "all_proxy="
set "NO_PROXY=*"
set "no_proxy=*"

rem COM-порт платы. CH340 на этой машине определяется как COM11
rem (проверено: Get-CimInstance Win32_SerialPort -> "USB-SERIAL CH340 (COM11)").
rem Если Windows выдаст другой номер — поменяйте только эту строку.
set "COM_PORT=COM11"

if /I "%1"=="flash" (
    idf.py -p %COM_PORT% -b 460800 flash
    goto :eof
)
if /I "%1"=="monitor" (
    idf.py -p %COM_PORT% monitor
    goto :eof
)
if /I "%1"=="flash-monitor" (
    idf.py -p %COM_PORT% -b 460800 flash monitor
    goto :eof
)

idf.py %*
