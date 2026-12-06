@echo off
setlocal
pushd "%~dp0"

where cl.exe >nul 2>nul
if errorlevel 1 call :find_msvc
if errorlevel 1 goto failed
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Use the x64 Native Tools Command Prompt for Visual Studio.
    goto failed
)

if not exist build mkdir build
if errorlevel 1 goto failed
pushd build
set "mouse_split_flags=/nologo /std:c++17 /permissive- /utf-8 /W4 /WX /EHsc /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 /I..\src"
if /i "%~1"=="--analyze" set "mouse_split_flags=%mouse_split_flags% /analyze"
set "mouse_split_core=..\src\core\engine.cpp ..\src\core\input_model.cpp"
set "mouse_split_win32=..\src\platform\win32"
set "mouse_split_platform=%mouse_split_win32%\session.cpp %mouse_split_win32%\desktop.cpp %mouse_split_win32%\inventory.cpp %mouse_split_win32%\interceptor.cpp %mouse_split_win32%\overlay.cpp %mouse_split_win32%\preferences.cpp"
set "mouse_split_link=user32.lib gdi32.lib wtsapi32.lib shell32.lib ole32.lib advapi32.lib uuid.lib /MANIFEST:EMBED /MANIFESTUAC:NO /MANIFESTINPUT:..\assets\windows\MouseSplit.manifest"
cl.exe %mouse_split_flags% /Fe:MouseSplit.exe ^
    ..\src\frontends\legacy\gui.cpp ..\src\application\controller.cpp ..\src\application\diagnostic_log.cpp ^
    %mouse_split_core% %mouse_split_platform% ^
    /link /SUBSYSTEM:WINDOWS %mouse_split_link% comctl32.lib comdlg32.lib dwmapi.lib
set "mouse_split_build_result=%errorlevel%"
if "%mouse_split_build_result%"=="0" call :build_cli
if "%mouse_split_build_result%"=="0" if /i "%~1"=="--test" call :test
popd
if not "%mouse_split_build_result%"=="0" goto failed
popd
exit /b 0

:find_msvc
set "mouse_split_vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%mouse_split_vswhere%" for /f "usebackq tokens=*" %%V in (`"%mouse_split_vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
where cl.exe >nul 2>nul
if not errorlevel 1 exit /b 0
for %%V in (18 2022) do (
    if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\%%V\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
        call "%ProgramFiles(x86)%\Microsoft Visual Studio\%%V\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
        where cl.exe >nul 2>nul
        if not errorlevel 1 exit /b 0
    )
)
echo MSVC x64 not found. Install Visual Studio Build Tools with Desktop development with C++.
exit /b 1

:test
cl.exe %mouse_split_flags% /Fe:engine-test.exe ..\tests\engine_test.cpp ..\src\core\engine.cpp
if errorlevel 1 goto test_failed
engine-test.exe
if errorlevel 1 goto test_failed
cl.exe %mouse_split_flags% /Fe:replay-test.exe ..\tests\replay_test.cpp engine.obj input_model.obj replay.obj
if errorlevel 1 goto test_failed
replay-test.exe
if errorlevel 1 goto test_failed
cl.exe %mouse_split_flags% /Fe:platform-test.exe ..\tests\platform_test.cpp ^
    diagnostic_log.obj preferences.obj session.obj engine.obj input_model.obj inventory.obj interceptor.obj overlay.obj /link %mouse_split_link%
if errorlevel 1 goto test_failed
platform-test.exe
if errorlevel 1 goto test_failed
cl.exe %mouse_split_flags% /Fe:controller-test.exe ..\tests\controller_test.cpp ^
    controller.obj diagnostic_log.obj preferences.obj session.obj desktop.obj engine.obj input_model.obj inventory.obj interceptor.obj overlay.obj /link %mouse_split_link%
if errorlevel 1 goto test_failed
controller-test.exe
if errorlevel 1 goto test_failed
cl.exe %mouse_split_flags% /Fe:win32-multiplex.exe ..\tests\experiments\win32-multiplex.cpp /link user32.lib gdi32.lib
if errorlevel 1 goto test_failed
win32-multiplex.exe
if errorlevel 1 goto test_failed
call ..\tests\smoke.cmd
if errorlevel 1 goto test_failed
start "" /wait MouseSplit.exe --smoke
if errorlevel 1 goto test_failed
echo GUI smoke passed.
exit /b 0

:build_cli
cl.exe %mouse_split_flags% /DMOUSESPLIT_CLI /Fe:MouseSplit-cli.exe ..\src\frontends\cli\main.cpp ..\src\frontends\cli\replay.cpp ^
    session.obj desktop.obj engine.obj input_model.obj inventory.obj interceptor.obj overlay.obj preferences.obj ^
    /link %mouse_split_link%
set "mouse_split_build_result=%errorlevel%"
exit /b %mouse_split_build_result%

:test_failed
set "mouse_split_build_result=1"
exit /b 1

:failed
popd
exit /b 1
