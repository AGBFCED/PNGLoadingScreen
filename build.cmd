@echo off
setlocal
pushd "%~dp0"
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto novs
for /f "usebackq tokens=*" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
if not defined vs goto novs
call "%vs%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo
if errorlevel 1 goto fail
if not exist build mkdir build
if not exist dist\PNGLoadingScreen\SKSE\Plugins mkdir dist\PNGLoadingScreen\SKSE\Plugins
set "opts=/nologo /std:c++20 /utf-8 /MT /O2 /EHsc /W4 /permissive- /DWIN32_LEAN_AND_MEAN /DNOMINMAX /Fo:build\"
set "libs=ole32.lib shell32.lib windowscodecs.lib uuid.lib xmllite.lib shlwapi.lib"
fxc.exe /nologo /O3 /T vs_5_0 /E vsMain /Vn backgroundVS /Fh build\BackgroundVS.h src\Background.hlsl
if errorlevel 1 goto fail
fxc.exe /nologo /O3 /T ps_5_0 /E psMain /Vn backgroundPS /Fh build\BackgroundPS.h src\Background.hlsl
if errorlevel 1 goto fail
cl %opts% /LD src\Plugin.cpp src\Images.cpp src\Tooltips.cpp /Fe:dist\PNGLoadingScreen\SKSE\Plugins\PNGLoadingScreen.dll /link /IMPLIB:build\PNGLoadingScreen.lib %libs%
if errorlevel 1 goto fail
if /i "%~1"=="compile" goto success
cl %opts% tests\Tests.cpp build\Images.obj build\Tooltips.obj /Fe:build\Tests.exe /link d3d11.lib dxgi.lib %libs%
if errorlevel 1 goto fail
build\Tests.exe on
if errorlevel 1 goto fail
build\Tests.exe off
if errorlevel 1 goto fail
build\Tests.exe legacy
if errorlevel 1 goto fail
build\Tests.exe proxy
if errorlevel 1 goto fail
build\Tests.exe random
if errorlevel 1 goto fail
xcopy package\SKSE dist\PNGLoadingScreen\SKSE /I /Y /E >nul
if errorlevel 1 goto fail
tar.exe -acf dist\PNGLoadingScreen-Steam-1.5.97-1.6.1170-v0.10.1.zip -C dist\PNGLoadingScreen SKSE/Plugins/PNGLoadingScreen.dll SKSE/Plugins/PNGLoadingScreen.ini SKSE/Plugins/PNGLoadingScreen/Tooltips.xml SKSE/Plugins/PNGLoadingScreen/Images/QHD/README.txt SKSE/Plugins/PNGLoadingScreen/Images/FHD/README.txt
if errorlevel 1 goto fail
tar.exe -acf dist\PNGLoadingScreen-Steam-1.5.97-1.6.1170-v0.10.1-Update.zip -C dist\PNGLoadingScreen SKSE/Plugins/PNGLoadingScreen.dll
if errorlevel 1 goto fail
:success
popd
exit /b 0
:novs
echo Install Visual Studio 2022 with Desktop development with C++ and a Windows SDK.
:fail
popd
exit /b 1
