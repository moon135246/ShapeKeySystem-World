@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\build\dx11"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
set "TEMP=%OUT%"
set "TMP=%OUT%"
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT (echo MSVC x64 not found. & exit /b 1)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
pushd "%OUT%" || exit /b 1
fxc /nologo /T vs_5_0 /E SkyVS /Vn SkyVS /Fh SkyVS.h "%ROOT%\src\星盘.hlsl" || (popd & exit /b 1)
for %%E in (LuminousPS QuadPS) do (
    fxc /nologo /T ps_5_0 /E %%E /Vn %%E /Fh %%E.h "%ROOT%\src\星盘.hlsl" || (popd & exit /b 1)
)
cl /nologo /utf-8 /std:c++20 /MT /EHsc /O2 /W4 /DUNICODE /D_UNICODE /I. /I"%ROOT%\src" "%ROOT%\tools\test_dx11.cpp" /Fe:"%OUT%\test_dx11.exe" /link d3d11.lib user32.lib
if errorlevel 1 (popd & exit /b 1)
"%OUT%\test_dx11.exe"
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
