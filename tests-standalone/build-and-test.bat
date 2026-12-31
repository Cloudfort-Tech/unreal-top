@echo off
setlocal
rem Builds the engine-free Top core with nothing but MSVC and runs the assertions, which is how
rem the token format is proven on a machine without an Unreal Engine install.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR set "VSDIR=%ProgramFiles%\Microsoft Visual Studio\2022\Community"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (echo VCVARS_FAIL & exit /b 3)

rem vcvars64 leaves the Windows Kits out when the SDK registry key is missing. Only then, the newest
rem installed kit is added by hand.
if defined WindowsSDKVersion if not "%WindowsSDKVersion%"=="\" goto sdk_ready
set "KITS=%ProgramFiles(x86)%\Windows Kits\10"
set "KIT="
for /f "delims=" %%i in ('dir /b /ad /on "%KITS%\Lib\10.*" 2^>nul') do set "KIT=%%i"
if not defined KIT (echo SDK_NOT_FOUND & exit /b 3)
set "LIB=%LIB%;%KITS%\Lib\%KIT%\um\x64;%KITS%\Lib\%KIT%\ucrt\x64"
set "INCLUDE=%INCLUDE%;%KITS%\Include\%KIT%\um;%KITS%\Include\%KIT%\shared;%KITS%\Include\%KIT%\ucrt"

:sdk_ready
cd /d "%~dp0"
if not exist build mkdir build
if not exist build\tool mkdir build\tool

cl /nologo /W4 /EHsc /std:c++17 /utf-8 /I"..\com.top.client\Source\TopClient\Public" ^
   TopCoreTest.cpp "..\com.top.client\Source\TopClient\Private\TopWire.cpp" ^
   /Fe"build\top-core-test.exe" /Fo"build\\"
if errorlevel 1 (echo COMPILE_FAIL & exit /b 1)

rem The parity script pairs this exe with the Go verifier, so it is built beside the tests.
cl /nologo /W4 /EHsc /std:c++17 /utf-8 /I"..\com.top.client\Source\TopClient\Public" ^
   "..\tools\top-token-tool.cpp" "..\com.top.client\Source\TopClient\Private\TopWire.cpp" ^
   /Fe"build\top-token-tool.exe" /Fo"build\tool\\"
if errorlevel 1 (echo TOOL_COMPILE_FAIL & exit /b 1)

build\top-core-test.exe
if errorlevel 1 (echo TEST_FAIL & exit /b 1)

echo TEST_OK
endlocal
