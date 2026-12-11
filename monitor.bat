@echo off
rem Монитор порта панели. CH340 на этой машине = COM11.
call C:\esp\v5.5.3\esp-idf\export.bat
cd /d "%~dp0"
idf.py -p COM11 monitor
