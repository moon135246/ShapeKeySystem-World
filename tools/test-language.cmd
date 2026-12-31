@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\build\tests\language"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
set "TEMP=%OUT%"
set "TMP=%OUT%"
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT (echo MSVC x64 not found. & exit /b 1)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
pushd "%OUT%" || exit /b 1
set "V="
for /f "usebackq tokens=2,3" %%I in ("%ROOT%\src\版本.hpp") do if "%%I"=="SKS_VERSION" set "V=%%~J"
if not defined V exit /b 1
rc /nologo /c 65001 /d SKS_FILE_VERSION=%V:.=,%,0 /i "%ROOT%\src" /i "%ROOT%\assets" /fo panel.res "%ROOT%\src\面板图像.rc" || exit /b 1
cl /nologo /utf-8 /std:c++20 /MT /EHsc /Od /DUNICODE /D_UNICODE /I"%ROOT%\src" "%ROOT%\tools\test_language.cpp" panel.res /Fe:"%OUT%\test_language.exe" /link normaliz.lib user32.lib windowsapp.lib comctl32.lib gdi32.lib gdiplus.lib shlwapi.lib uxtheme.lib
if errorlevel 1 (popd & exit /b 1)
set "DEST=%OUT%"
if not "%~1"=="" set "DEST=%~f1"
"%OUT%\test_language.exe" "%DEST%"
if errorlevel 1 (popd & exit /b 1)
for %%S in (precise sculpt group rule track) do (
    "%OUT%\test_language.exe" "%DEST%\%%S" %%S
    if errorlevel 1 (popd & exit /b 1)
)
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
