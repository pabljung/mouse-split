# Veredito técnico do MouseSplit 0.3.0

A entrega é uma prévia para Windows x64. O modelo C++ é compartilhado por execução Win32 e replay. Descoberta física, efeito nos aplicativos e modos ativos têm critérios próprios.

| Funcionalidade | Estado | Evidência ou limite |
| --- | --- | --- |
| Inventário de mouses e telas e diagnóstico do desktop | Implementada e validada | Win32 enumerou quatro coleções e duas telas no host. A contagem não identifica quantos periféricos físicos existem. |
| Janela, mapa, associação, preferências e exportação | Implementadas e validadas em software | Smoke Win32 e verificação de persistência local. DPI misto, aparência no desktop de entrada, integração com a bandeja e logon ainda dependem de ensaio interativo. |
| Movimento por dispositivo, sensibilidade, inversão, limites e arbitragem | Implementados e validados por simulação | O mesmo modelo executa no adaptador Win32. O replay prova somente o modelo. Inversão só interfere nas ações que o MouseSplit encaminha. |
| Captura e reprodução de trace | Implementadas e validadas por simulação e integração | O teste gravou e reabriu o cabeçalho de uma sessão real sem pacotes, e reproduziu um trace não vazio criado para teste. |
| Associação de dois mouses físicos, cursores virtuais e recorte visual em sessão ativa | Implementada e aguardando validação física | Em observação, a posição e a renderização dependem de atividade Raw Input dessas duas fontes. |
| Supressão de entrada legada | Experimental | Bloqueio agregado com hook temporário. Rejeição fora do desktop de entrada exercitada. Ausência de duplicação ou bloqueio indevido segue aberta. |
| Clique, roda e arraste no Switched | Experimental | Arbitra um ponteiro nativo. Movimento livre atualiza overlays, sem gerar hover externo. Envio e entrega são métricas distintas. |
| Recuperação pelo teclado e watchdog do processo | Experimental em modo ativo | Encerramento por solicitação passou sob tráfego de fila sem hook de supressão. Perda silenciosa e soltura após falha continuam exigindo testes no desktop de entrada. |
| Compatibilidade com comandos específicos de janela | Experimental | Dois controles `EDIT` mantiveram seleção e rolagem independentes quando acionados por comandos específicos. O segundo arraste tomou a captura do primeiro. |
| Split físico completo e Multiplex de produto | Não implementados | O mecanismo atual tem um único ponteiro e uma captura Win32. O pacote não anuncia dois arrastes nativos simultâneos. |
| Cursor, foco e captura de mouse independentes via `SendInput` ou HID virtual comuns | Tecnicamente inviáveis por esses mecanismos | As APIs preservam o modelo de estado compartilhado do Windows. Virtualização específica por aplicativo e cooperação representam outras arquiteturas. |
| Driver próprio e watchdog em processo separado | Não implementados | A supressão por dispositivo é uma linha de pesquisa para filtro assinado. O watchdog externo não torna a remoção do hook observável ou garante soltura depois de crash. |

[Auditoria e segurança](research/auditoria-0.3.md), [observação clean-room do MouseMux](research/mousemux-clean-room.md), [experimento Win32](research/multiplex-experiments.md), [medições](testing/performance-0.3.md), [roteiro físico](testing/sessao-assistida.md)
