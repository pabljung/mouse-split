# Instalação do MouseSplit

Extraia todo o ZIP x64 e abra **MouseSplit.exe** pelo Explorer na sessão local com os privilégios normais do usuário. Mantenha o executável na pasta com as DLLs e os plugins do Qt. O arquivo `.sha256` permite conferir a integridade do ZIP. O executável está sem assinatura Authenticode.

O manifesto declara DPI Per-Monitor V2, disponível no Windows 10 1703 e posterior. A matriz registra o que ainda precisa ser validado no Windows 10 e 11. [Documentação de DPI](https://learn.microsoft.com/en-us/windows/win32/hidpi/dpi-awareness-context), [matriz](compatibility/matriz.md)

## Primeira execução

1. Abra **Início**. Os mouses aparecem automaticamente. Mova cada um separadamente e veja o indicador **Em uso**.
2. Use **Identificar telas** para ver a numeração sobreposta. Arraste um mouse até uma tela para restringi-lo a ela. Para liberar todas ou escolher um conjunto, abra **Configurações → Por mouse**.
3. Clique em **Separar mouses** para testar movimento e cliques. **Prévia visual** exibe as posições virtuais com os cliques no ponteiro do Windows. Use **Parar** para voltar a editar as associações.
4. Para registrar eventos e contadores, abra **Diagnóstico**, selecione **Observar** e clique em **Iniciar teste**. A exportação de CSV fica disponível após parar.

Em **Início**, use **Personalizar** ao lado de um mouse para escolher um preset ou ajustar o visual na prévia. **Salvar alterações** grava a configuração no perfil. Inicie outra sessão para aplicá-la aos cursores. **Restaurar aparência** grava os valores padrão para o visual e mantém o apelido e o acesso a monitores.

Cada linha corresponde a uma origem de entrada anunciada pelo Windows. Alguns periféricos expõem mais de uma origem. Se dois mouses compartilham uma única origem, o MouseSplit recebe os movimentos na mesma linha.

O mapa também aceita arrastar uma linha até a tela desejada. A seção de perfis mantém nome, sensibilidade linear para movimento relativo, inversão de botões e cor por mouse. A inversão modifica somente as ações encaminhadas pelo Switched. Tema e perfis são locais ao usuário. O início com o Windows é opcional e abre com entrada nativa. [Chaves Run do Windows](https://learn.microsoft.com/en-us/windows/win32/setupapi/run-and-runonce-registry-keys)

## Ensaios ativos

Confirme primeiro a recuperação pelo teclado no seu desktop de ensaio. Os modos ativos exigem dois mouses, uma tela autorizada disponível por dispositivo, diagnóstico de desktop favorável e botões soltos no início. Os mouses podem compartilhar uma mesma tela.

- **Supressão (10 s)** testa bloqueio da entrada legada e preservação dos eventos Raw Input, sem reinjeção.
- **Separar mouses (Switched, 60 s)** encaminha ações com o ponteiro nativo compartilhado. O ponteiro acompanha o último mouse em movimento e fica com o mouse que mantém um arraste.

**Ctrl+Alt+F10** libera a entrada pelo teclado. **Esc** e **Restaurar entrada** funcionam com a janela em foco. Prazo, perda do desktop e mudanças detectadas de dispositivo ou tela também encerram o ensaio. Se uma soltura sintética falhar, pressione e solte fisicamente o botão correspondente. [Roteiro com as onze etapas](testing/sessao-assistida.md)

Para remover a prévia ou mover seu executável, desmarque **Iniciar com Windows** se a opção estiver habilitada. Encerre o aplicativo pela janela ou bandeja e remova a pasta extraída. Os perfis ficam em `%LOCALAPPDATA%\MouseSplit\preferences.txt`, onde podem ser preservados para outra versão.

Se você já tinha a inicialização automática ativada para um executável anterior, ative **Iniciar com o Windows** na versão nova para atualizar o caminho registrado.
