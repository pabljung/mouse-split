# Segurança

Use **Observar** para acompanhar dispositivos mantendo o fluxo nativo. **Supressão** e **Switched** são ensaios que instalam temporariamente um hook de mouse na sessão local. Use **Ctrl+Alt+F10** para parar, ou **Esc** com a janela em foco. O término desarma o hook e tenta liberar botões sintetizados. Se um botão permanecer pressionado após uma interrupção, pressione e solte o botão físico correspondente.

O executável declara `asInvoker` e `uiAccess=false`. O log de diagnóstico tem retenção local e a exportação para CSV depende do operador. O CSV inclui nomes de desktops, telas, contadores, posições e ações de mouse. A CLI de desenvolvimento, com `--details`, também pode exibir caminhos HID que devem ser omitidos de logs públicos.

Reporte falhas que possam impedir a recuperação, alterar entrada fora da sessão ou atingir outro usuário pela opção **Report a vulnerability** do GitHub, quando habilitada. Se o canal privado estiver indisponível, solicite contato aos mantenedores sem publicar detalhes sensíveis. Inclua o build do Windows, a versão, o modo e o resultado do atalho de emergência.

[Análise de segurança e desempenho](docs/research/seguranca-performance.md)
