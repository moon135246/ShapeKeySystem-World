@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0.") do set "ROOT=%%~fI"
set "SRC=%ROOT%\src"
set "B=%ROOT%\build"
set "PREVIEW="
if /i "%~1"=="--overlay-preview" (
    set "B=%ROOT%\build-preview"
    set "PREVIEW=/DSKS_OVERLAY_PREVIEW"
)
rem Use a build-relative path so library assertions do not embed the local checkout.
set "SH=..\third_party\SafetyHook"
if not exist "%B%" mkdir "%B%" || exit /b 1
set "TEMP=%B%"
set "TMP=%B%"
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT (echo MSVC x64 not found. & exit /b 1)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
pushd "%B%" || exit /b 1
call :compile "%~1"
set "result=%errorlevel%"
popd
exit /b %result%

:compile
set "V="
for /f "usebackq tokens=2,3" %%I in ("%SRC%\版本.hpp") do if "%%I"=="SKS_VERSION" set "V=%%~J"
if not defined V (echo Missing SKS_VERSION. & exit /b 1)
echo World ShapeKeySystem %V% - Windows x64
call "%SRC%\镜窗着色器.cmd" || exit /b 1
rc /nologo /c 65001 /d SKS_FILE_VERSION=%V:.=,%,0 /i "%SRC%" /i "%ROOT%\assets" /fo "%B%\panel.res" "%SRC%\面板图像.rc" || exit /b 1
set "ZFLAGS=/DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD"
cl /nologo /TC /O2 /MT /W3 /c %ZFLAGS% /I"%SH%" "%SH%\Zydis.c" /Fo"%B%\Zydis.obj" || exit /b 1
cl /nologo /utf-8 /O2 /MT /EHsc /I. /I"%SRC%" /std:c++latest /c /MP %ZFLAGS% %PREVIEW% /I"%SH%" "%SH%\safetyhook.cpp" "%SRC%\分人绘制.cpp" || exit /b 1
set "FLAGS=/nologo /std:c++20 /utf-8 /O2 /MT /EHsc /I. /I"%SRC%" /DUNICODE /D_UNICODE %PREVIEW%"
set "LIBS=d3d12.lib user32.lib comctl32.lib gdi32.lib normaliz.lib gdiplus.lib shlwapi.lib uxtheme.lib"
cl %FLAGS% /MP /LD "%SRC%\游戏内形态键.cpp" "%SRC%\中文面板.cpp" "%SRC%\表情镜窗口.cpp" panel.res Zydis.obj safetyhook.obj 分人绘制.obj /Fe:"%B%\WorldShapeKeys.dll" /link %LIBS% /DELAYLOAD:d3d11.dll delayimp.lib /Brepro || exit /b 1
if /i "%~1"=="--dll-only" exit /b 0
if defined PREVIEW exit /b 0
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File "%ROOT%\tools\package.ps1" -StageOnly || exit /b 1
exit /b 0
