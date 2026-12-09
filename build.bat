@echo off
setlocal

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Release"
set "PLATFORM=%~2"
if "%PLATFORM%"=="" set "PLATFORM=Win32"

set "MSBUILD="
for /f "usebackq delims=" %%I in (`where msbuild 2^>nul`) do (
    set "MSBUILD=%%I"
    goto :found_msbuild
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do (
        set "MSBUILD=%%I"
        goto :found_msbuild
    )
)

echo Error: MSBuild.exe not found. Run from a Visual Studio Developer Command Prompt or install Visual Studio.
exit /b 1

:found_msbuild
pushd "%~dp0" >nul 2>&1
if errorlevel 1 (
    echo Error: Failed to access "%~dp0"
    exit /b 1
)

echo Building %CONFIG%^|%PLATFORM% using "%MSBUILD%"...
"%MSBUILD%" "extfsk64.sln" /m /t:Build /p:Configuration=%CONFIG% /p:Platform=%PLATFORM%
set "RC=%ERRORLEVEL%"
popd
exit /b %RC%
