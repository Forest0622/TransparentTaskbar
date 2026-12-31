@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
if not exist build mkdir build
cd build
set "FLAGS=/nologo /O1 /utf-8 /MT /std:c++20 /EHsc /Gy /Gw"
cl %FLAGS% /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ..\icon.cpp || exit /b 1
icon.exe || exit /b 1
cl %FLAGS% /LD ..\Brush.cpp user32.lib advapi32.lib oleaut32.lib ole32.lib windowsapp.lib /link /opt:ref,icf /export:DllGetClassObject /out:Brush.dll || exit /b 1
rc /nologo /fo app.res ..\TransparentTaskbar.rc || exit /b 1
cl %FLAGS% ..\TransparentTaskbar.cpp user32.lib gdi32.lib shell32.lib advapi32.lib dwmapi.lib app.res /link /opt:ref,icf /subsystem:windows /out:透明任务栏.exe || exit /b 1
echo Built %CD%\透明任务栏.exe

