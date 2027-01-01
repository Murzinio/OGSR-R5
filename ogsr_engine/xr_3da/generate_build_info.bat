@echo off
rem "Development" argument: no time of day, and the header is rewritten only when its content changes,
rem so that resource.rc and the link are not redone by every build. Without it the behaviour is unchanged.
set OUT=ogsr_build_info.hpp
if "%~1"=="Development" set OUT=ogsr_build_info.tmp
type nul > %OUT% || exit /b 1
for /f %%a in ('powershell -NoProfile -Command "Get-Date -Format dd.MM.yyyy_HH:mm:ss"') do set datetime=%%a
set BUILD_DATE=%datetime:~0,10%
set BUILD_TIME=%datetime:~11%
set BUILD_YEAR=%datetime:~6,4%
if "%~1"=="Development" set BUILD_TIME=Development
::echo #pragma once> ogsr_build_info.hpp
echo #define BUILD_DATE "%BUILD_DATE%">> %OUT%
echo #define BUILD_TIME "%BUILD_TIME%">> %OUT%
echo #define BUILD_YEAR "%BUILD_YEAR%">> %OUT%
IF DEFINED APPVEYOR_BUILD_VERSION (
echo #define APPVEYOR_BUILD_VERSION "%APPVEYOR_BUILD_VERSION%">> %OUT%
)
IF DEFINED APPVEYOR_REPO_NAME (
echo #define APPVEYOR_REPO_NAME "%APPVEYOR_REPO_NAME%">> %OUT%
)
IF DEFINED CONFIGURATION_GA (
echo #define CONFIGURATION_GA "%CONFIGURATION_GA%">> %OUT%
)
if not "%~1"=="Development" exit /b 0
fc /b %OUT% ogsr_build_info.hpp >nul 2>&1
if errorlevel 1 (move /y %OUT% ogsr_build_info.hpp >nul) else (del %OUT%)
