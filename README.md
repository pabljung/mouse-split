# MouseSplit

O MouseSplit 0.5.0 é uma prévia open source para identificar mouses e configurar onde cada um pode se mover. A interface Qt Quick é compatível com Windows 10 1809 ou posterior e Windows 11, em x64. A validação de interações independentes em programas reais continua aberta.

| Modo | Situação |
| --- | --- |
| Nativo | Comportamento padrão do Windows com identificação passiva por mouse. |
| Prévia visual | Registra Raw Input e mostra as posições virtuais. O ponteiro e os cliques do Windows permanecem ativos. |
| Supressão | Teste de até 10 s que mede o bloqueio legado sem reinjeção. |
| Separar mouses (Switched) | Ensaio de até 60 s. O ponteiro nativo acompanha o mouse em uso, com um marcador na cor dele. Os outros mouses mantêm posições virtuais e o Windows processa as interações em série. |
| Split | Posições virtuais independentes implementadas. Supressão e interação por dispositivo em aplicações reais aguardam validação física. |
| Multiplex | Interações genuinamente simultâneas em aplicações Win32 arbitrárias ainda carecem de demonstração. |

## Primeira execução

Extraia todo o ZIP portátil e abra **MouseSplit.exe** pelo Explorer como usuário padrão. Em **Início**, mova um mouse de cada vez para identificar a entrada dele. Um mouse novo pode acessar todas as telas. Arraste-o até um monitor para restringir o acesso ou escolha um conjunto em **Configurações → Por mouse**. A mesma área permite salvar apelido, cor e a exibição do nome junto ao ponteiro. **Separar mouses** inicia o teste e **Ctrl+Alt+F10** restaura a entrada nativa.

Use a aba **Diagnóstico** para os testes e a exportação de CSV. O painel **Desktop de entrada** informa se o processo está no mesmo desktop que recebe a entrada. [Instalação](docs/instalacao.md) · [Roteiro de sessão assistida](docs/testing/sessao-assistida.md) · [Pesquisa sobre o erro 5](docs/research/desktop-acesso.md)

## Desenvolvimento

```powershell
cmake -S . -B build/qt -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/msvc2022_64
cmake --build build/qt --config Release
ctest --test-dir build/qt -C Release --output-on-failure
.\package-qt.ps1
```

Instale CMake 3.25 ou superior, Qt 6.8 ou superior e MSVC x64. A CI usa Qt 6.12.1. O motor, a CLI e o controlador compilam sem Qt. [Compilação e distribuição](docs/desenvolvimento.md) · [Arquitetura da migração](docs/architecture/qt-quick.md)

- [Investigação do Windows](docs/research/windows-input.md) e [soluções de referência](docs/research/solucoes.md)
- [Interceptação e duplicação](docs/research/interceptacao.md)
- [MouseMux observado no host](docs/research/mousemux-clean-room.md) e [auditoria 0.3.0](docs/research/auditoria-0.3.md)
- [Captura e replay](docs/testing/replay.md) e [medições 0.3.0](docs/testing/performance-0.3.md)
- [Cadência e latência dos overlays em 0.5.0](docs/testing/cursor-performance.md)
- [Interações simultâneas e Multiplex](docs/research/multiplex.md)
- [Arquitetura](docs/architecture/arquitetura.md) e [decisão de entrada](docs/adr/0001-entrada.md)
- [Validação manual](docs/testing/validacao.md), [evidências obtidas](docs/testing/evidencias.md) e [compatibilidade](docs/compatibility/matriz.md)
- [Veredito técnico 0.3.0](docs/versao-0.3.0.md)
- [Contribuição](CONTRIBUTING.md), [segurança](SECURITY.md) e [roadmap](docs/roadmap.md)

O MouseSplit roda com os privilégios do usuário e usa APIs nativas do Windows. A prévia é portátil. Os diagnósticos permanecem locais, com exportação solicitada pelo operador.
