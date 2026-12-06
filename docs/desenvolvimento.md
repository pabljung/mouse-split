# Guia de desenvolvimento

Instale o workload **Desktop development with C++**, CMake 3.25 ou mais recente e o kit Qt 6 para MSVC x64 com Qt Quick e Qt Quick Controls. A CI usa Qt 6.12.1. A configuração mínima é Qt 6.8. [Qt para Windows](https://doc.qt.io/qt-6.12/windows.html)

```powershell
cmake -S . -B build/qt -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/msvc2022_64
cmake --build build/qt --config Release --parallel
ctest --test-dir build/qt -C Release --output-on-failure
```

Com o gerador Visual Studio, os executáveis ficam em `build/qt/Release`. Para abrir `MouseSplit.exe` diretamente da compilação, inclua a pasta `bin` do kit Qt no `PATH` ou use o ZIP portátil. O teste `qt-gui` verifica o QML, a associação, a leitura das preferências gravadas em uma pasta temporária e o ciclo de observação. A CLI oferece `--inventory`, `--observe`, `--desktop` e replay. O procedimento físico cobre a entrega de eventos a aplicativos reais. [Validação assistida](testing/sessao-assistida.md)

A [arquitetura Qt Quick](architecture/qt-quick.md) descreve onde ficam o motor, os adaptadores Win32, o estado da aplicação e os componentes de interface.

Para testar a interface Win32 de referência e o motor sem o SDK do Qt, use `build.cmd --test` e `build.cmd --analyze`. Também é possível configurar o CMake com `-DMOUSESPLIT_QT=OFF -DMOUSESPLIT_LEGACY_GUI=ON`. Preserve a implementação de referência enquanto a validação física da nova interface estiver pendente.

## Saídas e diagnóstico

O inventário mostra o número de coleções e retângulos em pixels físicos. A opção CLI `--details` inclui caminhos identificadores da máquina. Na janela, compare `thread desktop`, `input desktop` e os resultados de `GetCursorPos` e `GetClipCursor`. Movimente um mouse de cada vez para comparar os contadores por coleção. [Causa medida do erro 5](research/desktop-acesso.md)

Em Switched, `submitted` conta registros inseridos por SendInput, `own` callbacks marcados no hook e `raw_own` ecos Raw Input com a marca. `contention` conta pacotes de interação descartados durante o arraste de outro mouse. `unknown` conta fontes sem associação. As três filas têm semânticas próprias, então as contagens brutas não funcionam como prova de equivalência. [Investigação](research/windows-input.md)

## Geração de artefatos

```powershell
.\package-qt.ps1 -BuildDirectory build/qt
Get-FileHash .\dist\MouseSplit-0.6.0-qt-win-x64.zip -Algorithm SHA256
```

O CMake usa a ferramenta de implantação do Qt para reunir DLLs, plugins de plataforma e módulos QML. O script imprime o caminho da pasta pronta para executar e grava o ZIP e o SHA-256 em `dist/`. Verifique o executável a partir de uma pasta extraída com o SDK ausente do `PATH`. [Implantação do Qt para Windows](https://doc.qt.io/qt-6.12/windows-deployment.html)

O projeto é MIT. A aplicação vincula dinamicamente os componentes Qt de código aberto sob LGPL v3. O pacote acompanha as licenças LGPL e GPL v3 e o aviso da versão exata. Para uma publicação, disponibilize o código-fonte correspondente dos módulos Qt efetivamente incluídos, com os avisos e scripts de compilação aplicáveis, junto do binário. Preserve a possibilidade de substituir as DLLs e depurar modificações. Inclua o SHA-256 e a cobertura de compatibilidade verificada no texto da prévia. [Obrigações da LGPL segundo o Qt](https://www.qt.io/development/open-source-lgpl-obligations)
