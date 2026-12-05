# Instalação do MouseSplit

A versão é portátil. Extraia o ZIP x64 e abra **MouseSplit.exe** pelo Explorer, em sua sessão local do Windows. Use os privilégios normais do seu usuário. O arquivo `.sha256` permite verificar a integridade do ZIP. O executável está sem assinatura Authenticode.

O manifesto declara DPI Per-Monitor V2, disponível no Windows 10 1703 e posterior. A matriz registra o que ainda precisa ser validado no Windows 10 e 11. [Documentação de DPI](https://learn.microsoft.com/en-us/windows/win32/hidpi/dpi-awareness-context), [matriz](compatibility/matriz.md)

## Diagnóstico

1. Clique em **Identificar telas** para ver a numeração sobreposta.
2. Selecione **Observar**, clique em **Iniciar** e mova cada mouse separadamente. A linha que recebe os pacotes indica a coleção Raw Input.
3. Clique em **Restaurar entrada**, selecione a linha do mouse, escolha a tela e clique em **Associar à tela**. Repita para cada coleção. Enquanto a captura estiver parada, você pode trocar as associações sem fechar o programa.
4. Abra **Diagnóstico**, selecione uma etapa do roteiro, clique em **Marcar início** e registre o resultado observado. A exportação de CSV fica disponível após parar.

O mapa também aceita arrastar uma linha até a tela desejada. A seção de perfis mantém nome, sensibilidade linear para movimento relativo, inversão de botões e cor por mouse. A inversão modifica somente as ações encaminhadas pelo Switched. Tema e perfis são locais ao usuário. O início com o Windows é opcional e abre com entrada nativa. [Chaves Run do Windows](https://learn.microsoft.com/en-us/windows/win32/setupapi/run-and-runonce-registry-keys)

## Ensaios ativos

Confirme primeiro a recuperação pelo teclado no seu desktop de ensaio. Os modos ativos exigem todas as coleções associadas explicitamente em pelo menos duas telas, diagnóstico de desktop favorável e botões soltos no início.

- **Supressão (10 s)** testa bloqueio da entrada legada e preservação dos eventos Raw Input, sem reinjeção.
- **Switched (60 s)** testa ações serializadas com o ponteiro nativo compartilhado.

**Ctrl+Alt+F10** libera a entrada pelo teclado. **Esc** e **Restaurar entrada** funcionam com a janela em foco. Prazo, perda do desktop e mudanças detectadas de dispositivo ou tela também encerram o ensaio. Se uma soltura sintética falhar, pressione e solte fisicamente o botão correspondente. [Roteiro com as onze etapas](testing/sessao-assistida.md)

Para remover a prévia ou mover seu executável, desmarque **Iniciar com Windows** se a opção estiver habilitada. Encerre o aplicativo pela janela ou bandeja e remova a pasta extraída. Os perfis ficam em `%LOCALAPPDATA%\MouseSplit\preferences.txt`, onde podem ser preservados para outra versão.
