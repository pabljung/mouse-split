# MouseSplit

O MouseSplit 0.3.1 é uma prévia open source para associar mouses a monitores no Windows 10 e 11. A janela tem uma visão geral com o mapa das telas e associação por arraste, além de áreas de configurações e diagnóstico. A prova de viabilidade para interações independentes em programas reais continua aberta.

| Modo | Situação |
| --- | --- |
| Nativo | Comportamento padrão do Windows enquanto a captura está parada. |
| Observar | Registra Raw Input e mostra cursores virtuais mantendo a entrada nativa. |
| Supressão | Teste de até 10 s que mede o bloqueio legado sem reinjeção. |
| Switched | Ensaio de até 60 s que serializa cliques, roda e arraste com o ponteiro nativo compartilhado. O movimento livre atualiza cursores virtuais. |
| Split | Posições virtuais independentes implementadas. Supressão e interação por dispositivo em aplicações reais aguardam validação física. |
| Multiplex | Interações genuinamente simultâneas em aplicações Win32 arbitrárias ainda carecem de demonstração. |

## Primeira execução

Extraia o ZIP x64 e abra **MouseSplit.exe** pelo Explorer na sessão local, como usuário padrão. Clique em **Identificar telas**. Em **Observar**, mova um mouse por vez para relacionar os periféricos físicos às linhas do inventário. Pare para associar cada mouse pelo mapa ou pela seleção de tela. **Ctrl+Alt+F10** encerra os ensaios ativos pelo teclado.

Use o [roteiro de sessão assistida](docs/testing/sessao-assistida.md) para registrar resultados e exportar CSV. O diagnóstico no topo informa se o processo está no mesmo desktop que recebe a entrada. [Instalação](docs/instalacao.md) · [Pesquisa sobre o erro 5](docs/research/desktop-acesso.md)

## Desenvolvimento

```powershell
.\build.cmd --test
.\build.cmd --analyze
```

- [Investigação do Windows](docs/research/windows-input.md) e [soluções de referência](docs/research/solucoes.md)
- [Interceptação e duplicação](docs/research/interceptacao.md)
- [MouseMux observado no host](docs/research/mousemux-clean-room.md) e [auditoria 0.3.0](docs/research/auditoria-0.3.md)
- [Captura e replay](docs/testing/replay.md) e [medições 0.3.0](docs/testing/performance-0.3.md)
- [Interações simultâneas e Multiplex](docs/research/multiplex.md)
- [Arquitetura](docs/architecture/arquitetura.md) e [decisão de entrada](docs/adr/0001-entrada.md)
- [Validação manual](docs/testing/validacao.md), [evidências obtidas](docs/testing/evidencias.md) e [compatibilidade](docs/compatibility/matriz.md)
- [Veredito técnico 0.3.0](docs/versao-0.3.0.md)
- [Contribuição](CONTRIBUTING.md), [segurança](SECURITY.md) e [roadmap](docs/roadmap.md)

O MouseSplit roda com os privilégios do usuário e usa APIs nativas do Windows. A prévia é portátil. Os diagnósticos permanecem locais, com exportação solicitada pelo operador.
