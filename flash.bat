@echo off
chcp 65001 >nul
setlocal
set "CLI=D:\clion2026\CLion 2026.2.2"
set "PROJ=D:\DIANKONG4\servo_work"
set "PROJF=D:/DIANKONG4/servo_work"
set "PATH=%CLI%\arm\bin;%CLI%\bin\mingw\bin;D:\OpenOCD\bin;%PATH%"
cd /d "%PROJ%"

echo [1/2] Build ...
"%CLI%\bin\cmake\win\x64\bin\cmake.exe" --build "%PROJ%\cmake-build-debug"
if errorlevel 1 goto fail

echo [2/2] Flash via ST-Link ...
openocd -f stlink_stm32f1.cfg -c "program %PROJF%/cmake-build-debug/servo_work.hex verify reset exit"
if errorlevel 1 goto fail

echo.
echo FLASH OK - board is running.
if /i not "%1"=="nopause" pause
exit /b 0

:fail
echo.
echo FAILED. Check ST-Link wiring (SWDIO/SWCLK/GND/3V3) and that no other tool holds the ST-Link.
if /i not "%1"=="nopause" pause
exit /b 1
