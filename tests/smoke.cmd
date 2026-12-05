@echo off
setlocal

MouseSplit-cli.exe --help > smoke-help.log
if errorlevel 1 exit /b 1
findstr /L /C:"Ctrl+Alt+F10" smoke-help.log >nul
if errorlevel 1 exit /b 1

MouseSplit-cli.exe --inventory > smoke-inventory.log
if errorlevel 1 exit /b 1
findstr /R /C:"^[0-9][0-9]* Raw Input mouse collections, [0-9][0-9]* desktop monitors$" smoke-inventory.log >nul
if errorlevel 1 exit /b 1

MouseSplit-cli.exe --switched --map 1:1 --map 1:2 >nul 2>&1
if not "%errorlevel%"=="1" exit /b 1
MouseSplit-cli.exe --switched --seconds 61 >nul 2>&1
if not "%errorlevel%"=="1" exit /b 1
MouseSplit-cli.exe --observe --map 1:1:1 >nul 2>&1
if not "%errorlevel%"=="1" exit /b 1
MouseSplit-cli.exe --replay ..\tests\two-mice.trace > smoke-two-mice.log
if errorlevel 1 exit /b 1
findstr /L /C:"accepted=4 duplicate=1" smoke-two-mice.log >nul
if errorlevel 1 exit /b 1

findstr /R /C:"^0 Raw Input" /C:", 0 desktop monitors$" smoke-inventory.log >nul
if not errorlevel 1 (
    echo Observation skipped because the runner has no Raw Input mouse or display.
    goto passed
)

MouseSplit-cli.exe --observe --seconds 1 --trace smoke-input.trace > smoke-observe.log
if errorlevel 1 exit /b 1
MouseSplit-cli.exe --replay smoke-input.trace > smoke-replay.log
if errorlevel 1 exit /b 1
findstr /L /C:"Replay only:" smoke-replay.log >nul
if errorlevel 1 exit /b 1
findstr /L /C:"Hook blocked=0 own=0 foreign=0" smoke-observe.log >nul
if errorlevel 1 exit /b 1

:passed
type smoke-inventory.log
echo Win32 smoke passed.
exit /b 0
