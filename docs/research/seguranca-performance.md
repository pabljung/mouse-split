# Segurança e desempenho

## Segurança operacional

- O Switched exige o desktop de entrada acessível, cursor sem restrição adicional, nenhum botão pressionado, associações completas e registro do atalho antes de armar o hook.
- O callback apenas consulta o estado atômico, classifica a entrada e decide a passagem. A thread do hook tem loop próprio e monitora o prazo e o heartbeat da thread Raw Input. O atalho **Ctrl+Alt+F10** abre a passagem antes de solicitar o encerramento.
- O estado volta ao comportamento nativo quando há erro de leitura, origem desconhecida, injeção externa, prazo, falha de reinjeção ou mudanças relevantes de sessão, energia e topologia. O motor tenta soltar os botões que registrou como pressionados. A saída forçada ou uma falha de envio de soltura ainda podem exigir pressionar e soltar o botão físico.
- A PoC não muda `ClipCursor`, não solicita elevação, não instala driver e não altera o desktop ou o foco por chamadas privilegiadas.

O Windows pode remover silenciosamente o hook após timeout. O heartbeat cobre travamento observável da thread principal, e o atraso do eco marcado indica ausência de callbacks após reinjeção. O primeiro evento após perda silenciosa do hook ainda pode chegar duas vezes. O descarte de pacotes no instante de ativação reduz a chance de repetir entrada anterior, com possível perda de entrada na fronteira temporal. Essas condições impedem promover o modo experimental sem evidência externa. [LowLevelMouseProc](https://learn.microsoft.com/en-us/windows/win32/winmsg/lowlevelmouseproc), [RegisterHotKey](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey), [UnhookWindowsHookEx](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-unhookwindowshookex)

O marcador de `dwExtraInfo` separa o próprio tráfego para diagnóstico e prevenção de realimentação. Sua presença não autentica a origem. `SendInput` pode falhar sem indicar especificamente que foi UIPI. A captura é compartilhada e impõe um único proprietário do arraste nativo. [MOUSEINPUT](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-mouseinput), [SendInput](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput), [SetCapture](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setcapture)

## Metodologia

A PoC usa QPC para medir o maior intervalo entre o primeiro pacote que sujou a posição e a submissão da atualização do overlay, além do maior tempo de chamada de `SendInput`. Esses tempos internos excluem tempo de transporte HID e composição da imagem. Para a latência ponta a ponta, use instrumentação externa ou vídeo de alta velocidade.

Registre tempo de CPU do processo e memória em repouso, movimento intenso e arraste. Informe amostra, duração e denominador de CPU. Meça os dois fluxos de entrada, eventos roteados, contendas e contagem de ações visíveis no aplicativo. Use percentis, verifique perda e duplicação por gesto e execute sessões prolongadas. A observação curta no host só deu base para uma medida de repouso.

Evite comparar diretamente `WM_MOUSEMOVE` com número de pacotes Raw Input. O Windows pode combinar movimentos para entrega legada. Teste 125, 500, 1000 Hz e frequências maiores quando disponíveis. `GetRawInputBuffer` é candidato a otimização após medir backlog e perda no caminho atual. [QPC](https://learn.microsoft.com/en-us/windows/win32/sysinfo/acquiring-high-resolution-time-stamps), [Using Raw Input](https://learn.microsoft.com/en-us/windows/win32/inputdev/using-raw-input), [registro de evidência](../testing/evidencias.md)
