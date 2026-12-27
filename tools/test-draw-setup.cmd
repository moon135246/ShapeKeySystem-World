@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\build\draw-setup"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
set "TEMP=%OUT%"
set "TMP=%OUT%"
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT (echo MSVC x64 not found. & exit /b 1)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
pushd "%OUT%" || exit /b 1
cl /nologo /utf-8 /std:c++latest /MT /EHsc /O2 /DUNICODE /D_UNICODE /I"%ROOT%\tools\draw_fixture" /I"%ROOT%\src" "%ROOT%\tools\test_draw_setup.cpp" /Fe:"%OUT%\setup.exe" /link d3d12.lib dxgi.lib user32.lib normaliz.lib || exit /b 1
for %%T in (plain four dlss4 mhwss already starting mismatch unload edge timeout pressure retry unavailable changed spl12 spl11 spl-retry spl-busy spl-dlss spl-mismatch spl11-changed) do (
    "%OUT%\setup.exe" %%T || exit /b 1
)
popd
exit /b 0
