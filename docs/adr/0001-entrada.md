# ADR 0001 — Raw Input e arbitragem em user mode na PoC

**Estado:** aceito para experimentar. Aprovado para observação no ambiente disponível. A interação externa continua sem validação.

Usar Raw Input para o inventário e as posições, sobreposições para os cursores e `WH_MOUSE_LL` mais `SendInput` apenas no Switched de duração limitada. Exigir mapeamento de todas as coleções enumeradas, ao menos duas telas associadas, desktop de entrada e atalho de recuperação ativo.

`RIDEV_NOLEGACY` só modifica a entrega legada para a aplicação registrante. O hook omite o identificador físico, portanto não permite suprimir seletivamente por mouse de forma documentada. O Switched experimenta supressão de toda a entrada de mouse não marcada como sintetizada. O `SendInput` retorna ao fluxo único e é sujeito a UIPI. [RAWINPUTDEVICE](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-rawinputdevice), [MSLLHOOKSTRUCT](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-msllhookstruct), [SendInput](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput)

Evitar mensagens de mouse postadas diretamente ao HWND como estratégia genérica. `WindowFromPoint` e `ScreenToClient` ajudam a identificar janela e coordenadas cliente, mas `PostMessage` e `SendMessage` não criam estado de dispositivo, foco nem captura, dependem do comportamento da janela e também sofrem restrições de UIPI. [WindowFromPoint](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-windowfrompoint), [PostMessage](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-postmessagew), [SendMessage](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendmessagew)

A decisão deve ser revista se o ensaio mostrar duplicação, entrega fora do alvo ou recuperação inconsistente. Bloqueio seletivo por origem é uma investigação para filtro de dispositivo, condicionada a assinatura, desligamento seguro e distribuição sustentável. Garantias de interações simultâneas devem ser avaliadas separadamente. [Validação](../testing/validacao.md)
