@echo off
setlocal
pushd "%~dp0"

if not exist build\MouseSplit.exe (
    echo Build MouseSplit.exe before packaging.
    popd
    exit /b 1
)
if not exist build\MouseSplit-cli.exe (
    echo Build MouseSplit-cli.exe before packaging.
    popd
    exit /b 1
)
if not exist dist mkdir dist
if errorlevel 1 goto failed
set "mouse_split_archive=dist\MouseSplit-0.3.1-win-x64.zip"
set "mouse_split_binary=dist\MouseSplit-0.3.1-win-x64.exe"
copy /b /y "build\MouseSplit.exe" "%mouse_split_binary%" >nul
if errorlevel 1 goto failed
tar.exe -a -cf "%mouse_split_archive%" LICENSE README.md CHANGELOG.md SECURITY.md CONTRIBUTING.md docs -C build MouseSplit.exe MouseSplit-cli.exe
if errorlevel 1 goto failed
powershell.exe -NoProfile -Command "$ErrorActionPreference = 'Stop'; foreach ($artifact in @('%mouse_split_archive%', '%mouse_split_binary%')) { $path = [IO.Path]::GetFullPath($artifact); $file = [IO.File]::OpenRead($path); $sha = [Security.Cryptography.SHA256]::Create(); try { $hex = [BitConverter]::ToString($sha.ComputeHash($file)).Replace('-', '').ToLowerInvariant(); [IO.File]::WriteAllText($path + '.sha256', ($hex + '  ' + [IO.Path]::GetFileName($path) + [Environment]::NewLine)) } finally { $sha.Dispose(); $file.Dispose() } }"
if errorlevel 1 goto failed
popd
exit /b 0

:failed
popd
exit /b 1
