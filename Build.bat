@echo off
setlocal
cd /d "%~dp0"
where geode >nul 2>nul
if errorlevel 1 (
    echo Geode CLI not found. Install the CLI and SDK 6.1.0 first.
    echo https://docs.geode-sdk.org/getting-started/geode-cli/
    pause
    exit /b 1
)
if not defined GEODE_SDK (
    echo GEODE_SDK is not set. Install and select SDK v6.1.0 first.
    pause
    exit /b 1
)
geode build --ninja
if errorlevel 1 (
   echo Build failed. See the compiler output above.
   pause
   exit /b 1
)
echo Build completed. Locate enots.gdartimporter.geode in the build output.
pause
