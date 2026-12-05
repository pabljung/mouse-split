# Interceptação e duplicação no MouseSplit 0.2.0

Raw Input entrega a coleção de origem no `hDevice`, e o MouseSplit usa esse identificador para cada posição virtual. O callback de `WH_MOUSE_LL` pode impedir propagação da entrada legada, mas recebe apenas os campos de `MSLLHOOKSTRUCT`. Ele não recebe o `hDevice`. O Windows não documenta uma chave de correlação nem ordenação comum entre `WM_INPUT` e esse callback. Timestamps, coordenadas ou índices de fila podem colidir sob dois mouses ou se desalinhar por coalescência. `RIDEV_NOLEGACY` afeta apenas o aplicativo que registra o dispositivo. [RAWINPUTHEADER](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-rawinputheader), [MSLLHOOKSTRUCT](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-msllhookstruct), [RAWINPUTDEVICE](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-rawinputdevice)

## Ensaios independentes

| Modo | O que mede | Como reprovar |
| --- | --- | --- |
| Observar | Origem Raw Input, contadores por coleção, isolamento das posições e recorte dos overlays. | A atividade de um mouse físico move o cursor virtual de outro ou ultrapassa o retângulo atribuído. |
| Supressão, até 10 s | O hook tenta bloquear todo mouse físico legado. Não chama SendInput. Compara divergência entre posição nativa amostrada, bloqueios agregados e origem Raw Input. | O ponteiro nativo acompanha movimento físico, os eventos Raw Input cessam, ou não há recuperação pelo prazo ou atalho. |
| Switched, até 60 s | Reaplica movimentos de arraste e ações de botão e roda por um ponteiro nativo compartilhado. Registra submissão, eco sintético e descarte. | O aplicativo destino recebe ação duplicada, em outra janela ou perde pressão, soltura ou foco. |

Contadores do hook separam movimento, botão e roda. A soma comprova quantas vezes o callback decidiu bloquear, sem identificar a coleção e sem demonstrar por si só o efeito no aplicativo. O CSV distingue atividade de movimento Raw Input e alteração da posição virtual. Isso preserva a evidência de movimento na borda, onde a posição permanece limitada. A leitura periódica de `GetCursorPos` pode perder deslocamentos transitórios entre amostras. Use também observação direta para o teste 5. [Sessão assistida](../testing/sessao-assistida.md)

## Falhas e janela residual

- O callback roda em thread separada. A restauração pelo teclado, o prazo, o watchdog, a mudança de desktop e de topologia desarmam o bloqueio. Um bloqueio sem atividade Raw Input correspondente por aproximadamente 200 ms também encerra o ensaio. Essa janela é uma heurística de saúde entre fluxos agregados.
- O Windows pode remover o hook silenciosamente após timeout. Se a sessão ainda acreditar que ele está ativo, uma ação legada pode passar e ser seguida de reinjeção. O eco marcado pode detectar a perda depois da tentativa. A ausência de falha na sessão curta não fecha essa janela.
- Ao armar, o motor ignora pacotes carimbados no mesmo tick ou em ticks anteriores. É possível descartar entrada física na fronteira do armamento. Essa decisão reduz reinjeção de eventos pré-armamento que já passaram pelo Windows.
- O marcador distingue a reinjeção da aplicação, e o hook encerra a sessão ao detectar injeção de outra fonte. O marcador é uma convenção local e o sucesso de `SendInput` significa inserção no fluxo, sujeito a UIPI. Uma confirmação com `SendInput(MOVE)` antes de cada clique acrescentaria tráfego, poderia deixar de valer logo depois da confirmação e separaria movimento e clique em chamadas distintas. O MouseSplit preserva posição e ação no mesmo lote.
- No encerramento, o programa tenta soltar botões que tenha pressionado por reinjeção. Se essa chamada falhar, o motivo aparece no diagnóstico e o operador pode precisar pressionar e soltar o botão físico. A supressão nativa é desarmada antes dessa tentativa.

[LowLevelMouseProc](https://learn.microsoft.com/en-us/windows/win32/winmsg/lowlevelmouseproc), [SendInput](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput), [MOUSEINPUT](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-mouseinput)

## Decisão sobre alternativas

Se o ensaio de supressão ou a interação serializada falharem, os resultados sustentam manter Observar e avaliar um filtro assinado no caminho de cada dispositivo para resolver a supressão por origem. Um filtro pode preservar a identidade e controlar a passagem antes da agregação. Aplicativos Win32 continuam sujeitos ao cursor, à ativação e à captura do Windows. Mensagens diretas por HWND ou virtualização específica por aplicativo passam a depender do destino. O teste local de criação de ponteiros sintéticos também rejeitou o tipo `PT_MOUSE`; toque e caneta são contratos diferentes. A escolha de um driver deve depender do resultado físico e de um plano de assinatura e recuperação. [Multiplex e alternativas](multiplex.md), [Moufiltr](https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/mouse-input-wdf-filter-driver-moufiltr/)
