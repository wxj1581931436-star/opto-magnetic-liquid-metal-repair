@echo off
setlocal

pushd "%~dp0.."
set "GCC=D:\MinGW\bin\gcc.exe"

if not exist "%GCC%" (
    echo [FAIL] gcc was not found at %GCC%
    echo Install MinGW or update the GCC path in host_tests\run_tests.cmd.
    popd
    pause
    exit /b 1
)

if not exist build-host mkdir build-host

"%GCC%" -std=c11 -Wall -Wextra -Werror -I main\core host_tests\test_logic.c main\core\light_locator.c main\core\xy_logic.c -o build-host\logic_tests.exe
if errorlevel 1 (
    echo [FAIL] Compilation failed.
    popd
    pause
    exit /b 1
)

build-host\logic_tests.exe
set "RESULT=%ERRORLEVEL%"
popd

if not "%RESULT%"=="0" (
    echo [FAIL] Logic tests failed.
    pause
    exit /b %RESULT%
)

echo.
echo [PASS] All logic tests passed.
pause
exit /b 0
