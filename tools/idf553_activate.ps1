# ============================================================
#  Скрипт активации ESP-IDF 5.5.3 для расширения ESP-IDF (VSCode).
#
#  Расширение вызывает его так:
#      powershell -ExecutionPolicy Bypass -NoProfile -File <этот файл> -e
#  и разбирает stdout как строки "ПЕРЕМЕННАЯ=значение".
#
#  Окружение берём у штатного export.bat (то же, что использует flash.bat),
#  поэтому «гаечный ключ», SDK Configuration Editor и build.bat собирают
#  проект ОДНИМ И ТЕМ ЖЕ тулчейном — GCC 14.2 из C:\Users\danik\.espressif.
#
#  Важно: не используем C:\Espressif\tools — там лежит GCC 15.2 от установки
#  ESP-IDF 6.0.1, который валит сборку esp_lcd_panel_rgb.c.
# ============================================================

$ErrorActionPreference = 'Continue'

$exportBat = 'C:\esp\v5.5.3\esp-idf\export.bat'
$lines = & cmd.exe /c "call `"$exportBat`" >nul 2>&1 && set"

$envs = @{}
foreach ($line in $lines) {
    if ($line -match '^([A-Za-z_][A-Za-z0-9_]*)=(.*)$') {
        $envs[$matches[1].ToUpper()] = $matches[2]
    }
}

# Значения на случай, если export.bat не выставил переменную в этом процессе
if (-not $envs.ContainsKey('IDF_PATH')) {
    $envs['IDF_PATH'] = 'C:\esp\v5.5.3\esp-idf'
}
if (-not $envs.ContainsKey('IDF_TOOLS_PATH')) {
    $envs['IDF_TOOLS_PATH'] = 'C:\Users\danik\.espressif'
}
if (-not $envs.ContainsKey('IDF_PYTHON_ENV_PATH')) {
    $envs['IDF_PYTHON_ENV_PATH'] = 'C:\Users\danik\.espressif\python_env\idf5.5_py3.13_env'
}
if (-not $envs.ContainsKey('ESP_IDF_VERSION')) {
    $envs['ESP_IDF_VERSION'] = '5.5'
}

$wanted = @(
    'IDF_PATH',
    'IDF_TOOLS_PATH',
    'IDF_PYTHON_ENV_PATH',
    'ESP_ROM_ELF_DIR',
    'OPENOCD_SCRIPTS',
    'ESP_IDF_VERSION',
    'PATH'
)

foreach ($name in $wanted) {
    if ($envs.ContainsKey($name)) {
        Write-Output ('{0}={1}' -f $name, $envs[$name])
    }
}
