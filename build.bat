@echo off
setlocal

set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
    )
)

call "%VCVARS%" >nul
if errorlevel 1 (
    echo Failed to initialize Visual Studio environment.
    exit /b 1
)

if not exist build mkdir build

rc /nologo /fo build\resource.res src\resource.rc
if errorlevel 1 exit /b 1

cl /nologo /std:c++20 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX /W3 ^
   /Fo:build\ /Fe:TorobTime.exe ^
   src\main.cpp ^
   src\calendar.cpp ^
   src\settings.cpp ^
   src\time_ir.cpp ^
   src\weather.cpp ^
   src\taskbar_hover.cpp ^
   src\popup_window.cpp ^
   src\tray_icon.cpp ^
   build\resource.res ^
   /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF ^
   user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib oleaut32.lib ^
   d2d1.lib dwrite.lib windowscodecs.lib shcore.lib winhttp.lib dwmapi.lib

if errorlevel 1 exit /b 1

echo.
echo Build succeeded: TorobTime.exe
for %%A in (TorobTime.exe) do echo Size: %%~zA bytes
endlocal
