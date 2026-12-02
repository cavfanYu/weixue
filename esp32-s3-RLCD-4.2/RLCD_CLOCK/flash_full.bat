@echo off
setlocal
REM Full flash helper for WeatherClock (ESP32-S3, ESP-IDF 5.5.1).
REM Usage: flash_full.bat [PORT]   e.g. flash_full.bat COM3
REM Writes ALL 5 images from build/flasher_args.json, not just the app bin.

set "IDF_PATH=C:\esp\v5.5.1\esp-idf"
set "IDF_TOOLS_PATH=C:\Espressif"
set "IDF_PYTHON_ENV_PATH=C:\Espressif\python_env\idf5.5_py3.13_env"
set "ESP_IDF_VERSION=5.5"
set "ESP_ROM_ELF_DIR=C:\Espressif\tools\esp-rom-elfs\20241011\"
set "PATH=C:\Espressif\tools\xtensa-esp-elf\esp-14.2.0_20241119\xtensa-esp-elf\bin;C:\Espressif\tools\cmake\3.30.2\bin;C:\Espressif\tools\ninja\1.12.1;C:\Espressif\tools\idf-exe\1.0.3;%IDF_PYTHON_ENV_PATH%\Scripts;%IDF_PATH%\tools;%PATH%"

set "PORT=%~1"
if "%PORT%"=="" set "PORT=COM3"

cd /d "%~dp0"
echo ==========================================================
echo  WeatherClock FULL flash   port=%PORT%
echo  0x0       bootloader/bootloader.bin
echo  0x8000    partition_table/partition-table.bin
echo  0xf000    ota_data_initial.bin
echo  0x20000   weather_clock.bin
echo  0xfa0000  srmodels/srmodels.bin
echo  Flash: 16MB / DIO / 80MHz
echo ==========================================================
echo.

"%IDF_PYTHON_ENV_PATH%\Scripts\python.exe" "%IDF_PATH%\tools\idf.py" -p %PORT% flash
if errorlevel 1 goto :fail

echo.
echo [OK] Flash complete, chip was hard-reset.
echo To watch the boot log:  idf.py -p %PORT% monitor   (115200 baud)
echo Or any serial terminal on %PORT% at 115200.
echo.
pause
exit /b 0

:fail
echo.
echo [FAIL] Flash failed - the USB link most likely dropped mid-write.
echo  1) Unplug and replug the USB cable.
echo  2) Use a short data cable and a rear motherboard USB port (no hub).
echo  3) Run this script again.
echo.
pause
exit /b 1
