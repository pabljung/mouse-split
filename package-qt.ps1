param(
    [string] $BuildDirectory = 'build/qt',
    [string] $CMake = 'cmake'
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not [IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory = Join-Path $root $BuildDirectory
}
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$appVersion = (Get-Content -LiteralPath (Join-Path $build 'mousesplit-version.txt') -Raw).Trim()
if ($appVersion -notmatch '^\d+\.\d+\.\d+$') {
    throw 'A versão do MouseSplit registrada na compilação é inválida.'
}
$qtVersion = (Get-Content -LiteralPath (Join-Path $build 'qt-version.txt') -Raw).Trim()
if ($qtVersion -notmatch '^6\.\d+\.\d+$') {
    throw 'A versão do Qt registrada na compilação é inválida.'
}
$series = $qtVersion.Substring(0, $qtVersion.LastIndexOf('.'))
$sources = "https://download.qt.io/official_releases/qt/$series/$qtVersion/submodules/"
$dist = Join-Path $root 'dist'
$bundle = "MouseSplit-$appVersion-qt-win-x64"
$stage = Join-Path $root ('build/stage-qt-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dist, $stage -Force | Out-Null
& $CMake --install $build --config Release --prefix $stage
if ($LASTEXITCODE -ne 0) { throw 'Falha ao instalar os arquivos para empacotamento.' }

foreach ($file in 'MouseSplit.exe', 'MouseSplit-cli.exe', 'Qt6Core.dll', 'Qt6Quick.dll',
                  'plugins/platforms/qwindows.dll', 'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
    if (-not (Test-Path -LiteralPath (Join-Path $stage $file) -PathType Leaf)) {
        throw "O pacote está incompleto. Falta $file."
    }
}

@"
MouseSplit $appVersion — licença MIT. Veja LICENSE.

O executável carrega Qt $qtVersion dinamicamente como DLLs substituíveis.
Qt é de The Qt Company Ltd. e de seus colaboradores e é fornecido sob LGPL v3
nesta distribuição. Os termos GPL v3 incorporados pela LGPL seguem junto.
O destinatário pode substituir o Qt por uma versão compatível, modificar as
bibliotecas e fazer engenharia reversa para depurar essas modificações.

Código-fonte dos módulos Qt da versão exata:
$sources

Para distribuição pública, disponibilize junto do ZIP binário o código-fonte
correspondente de cada módulo Qt efetivamente distribuído e os avisos de
dependências de terceiros da compilação.
"@ | Set-Content -LiteralPath (Join-Path $stage 'QT-NOTICE.txt') -Encoding utf8

$archive = Join-Path $dist "$bundle.zip"
& tar.exe -a -cf $archive -C $stage .
if ($LASTEXITCODE -ne 0) { throw 'Falha ao gerar o ZIP portátil.' }
$hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$archive.sha256", "$hash  $bundle.zip" + [Environment]::NewLine)
Write-Output "Executável: $(Join-Path $stage 'MouseSplit.exe')"
Write-Output "ZIP portátil: $archive"
