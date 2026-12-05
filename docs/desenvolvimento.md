# Guia de desenvolvimento

O projeto usa C++17, MSVC x64 e Windows SDK. Instale o workload **Desktop development with C++**. O script localiza o Build Tools ou usa o ambiente de um **x64 Native Tools Command Prompt for Visual Studio**.

```powershell
.\build.cmd
.\build.cmd --test
.\build.cmd --analyze
```

O aplicativo desktop fica em `build\MouseSplit.exe`. A compilação local também inclui `build\MouseSplit-cli.exe` para reproduzir inventário, observação e `--desktop` em diagnósticos de desenvolvimento. As opções de compilação usam `/W4 /WX` e vinculam o runtime C++ estaticamente. Os testes cobrem geometria, arbitragem, inventário Win32, janela de diagnóstico e início e fim da observação. A entrega de eventos a aplicativos reais exige o roteiro físico. [Validação assistida](testing/sessao-assistida.md)

## Saídas e diagnóstico

O inventário mostra o número de coleções e retângulos em pixels físicos. A opção CLI `--details` inclui caminhos identificadores da máquina. Na janela, compare `thread desktop`, `input desktop` e os resultados de `GetCursorPos` e `GetClipCursor`. Movimente um mouse de cada vez para comparar os contadores por coleção. [Causa medida do erro 5](research/desktop-acesso.md)

Em Switched, `submitted` conta registros inseridos por SendInput, `own` callbacks marcados no hook e `raw_own` ecos Raw Input com a marca. `contention` conta pacotes de interação descartados durante o arraste de outro mouse. `unknown` conta fontes sem associação. As três filas têm semânticas próprias, então as contagens brutas não funcionam como prova de equivalência. [Investigação](research/windows-input.md)

## Geração de artefatos

```powershell
.\build.cmd --test
.\build.cmd --analyze
.\package.cmd
Get-FileHash .\dist\MouseSplit-0.3.1-win-x64.zip -Algorithm SHA256
```

A CI executa compilação, testes e análise estática no Windows e disponibiliza o ZIP como artefato do workflow. Para publicar uma prévia, os mantenedores devem criar uma release marcada como **pre-release**, anexar o ZIP e seu SHA-256 e incluir o recorte de compatibilidade efetivamente validado. Uma release estável depende do resultado do roteiro físico. O pacote portátil está disponível antes da decisão sobre um instalador.
