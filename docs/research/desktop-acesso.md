# Diagnóstico do acesso ao cursor nativo

Investigação em 28 de novembro de 2026, Windows 11 build 26200. O erro 5 observado em `GetCursorPos` durante a PoC tem uma causa identificada no ambiente de execução do Codex. A thread do processo estava associada a um desktop de sandbox, enquanto o desktop que recebia a entrada do usuário era `Default`. A documentação de `GetCursorPos` exige que o desktop da thread seja o desktop de entrada, além de acesso `WINSTA_READATTRIBUTES` à window station. [GetCursorPos](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getcursorpos)

## Medição local

Um executável x64 temporário compilado com MSVC consultou as APIs abaixo sem solicitar elevação e sem instalar hooks ou alterar a área de trabalho. A fonte de sondagem ficou em `build/wininvest.cpp`, diretório ignorado pelo Git. A mesma incompatibilidade havia sido indicada pelo modo `--observe`, que registrou `GetCursorPos` com erro 5.

| Chamada ou propriedade | Resultado |
| --- | --- |
| `TokenElevation` | 0, token sem elevação |
| `ProcessIdToSessionId` | sessão 9 |
| `WTSGetActiveConsoleSessionId` | sessão 9 |
| `GetProcessWindowStation` e `UOI_NAME` | `WinSta0` |
| `GetThreadDesktop` e `UOI_NAME` | `CodexSandboxDesktop-…` |
| `OpenInputDesktop(DESKTOP_READOBJECTS)` e `UOI_NAME` | sucesso, `Default` |
| `OpenInputDesktop(DESKTOP_READOBJECTS | DESKTOP_CREATEWINDOW | DESKTOP_HOOKCONTROL)` | sucesso |
| `OpenWindowStationW(WinSta0, WINSTA_READATTRIBUTES)` | sucesso |
| `GetCursorPos` | falha, `ERROR_ACCESS_DENIED` (5) |
| `GetClipCursor` | sucesso, `[0,0,3840,1080]` |

A sessão do processo coincide com a sessão da console física. A window station interativa `WinSta0` e o desktop de entrada `Default` puderam ser abertos com os direitos testados. A diferença entre `GetThreadDesktop` e `OpenInputDesktop` explica a falha observada. A sondagem comprova esse diagnóstico para o processo lançado pelo Codex; ela não mede o comportamento do executável aberto diretamente pelo usuário em outro contexto. [Window stations](https://learn.microsoft.com/en-us/windows/win32/winstation/window-stations), [desktops](https://learn.microsoft.com/en-us/windows/win32/winstation/desktops), [OpenInputDesktop](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-openinputdesktop)

## Implicações para a validação

Quando o usuário abre a versão portátil no desktop interativo, a aplicação deve comparar sessão, window station, nome do desktop da thread e nome do desktop de entrada antes de habilitar Switched. Se ambos forem `Default` e `GetCursorPos` funcionar, o bloqueio específico observado no Codex estará resolvido. A execução com token sem elevação já abriu `WinSta0` e o desktop de entrada com direitos de janela e hook neste host. Não há evidência de que o MouseSplit precise ser elevado para ler o cursor na sessão interativa comum. Aplicativos elevados continuam sujeitos às regras próprias de integridade de `SendInput`. [Conexão da thread ao desktop](https://learn.microsoft.com/en-us/windows/win32/winstation/thread-connection-to-a-desktop), [SendInput](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput)

Uma thread que já criou janelas ou hooks não pode simplesmente trocar para outro desktop com `SetThreadDesktop`. A PoC cria uma janela de Raw Input e janelas de overlay durante a inicialização. Assim, uma tentativa tardia de troca não corrige o contexto de execução existente. A validação física deve iniciar o executável diretamente no desktop de entrada, com o usuário logado, e registrar o preflight antes de armar qualquer bloqueio. [SetThreadDesktop](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setthreaddesktop)

| Resultado do preflight | Interpretação e ação da aplicação |
| --- | --- |
| Sessão do processo difere da sessão que recebe entrada | Registrar sessões e impedir Switched nessa instância. |
| Window station difere de `WinSta0` | Registrar a estação atual e impedir Switched. Esta estação pode não receber entrada. |
| Desktop da thread difere do desktop de entrada | Registrar ambos os nomes e impedir Switched. Reabrir a aplicação a partir do desktop de entrada. |
| `OpenInputDesktop` falha durante UAC, bloqueio ou troca de desktop | Registrar o erro e manter a entrada nativa. O desktop seguro tem outra ACL e não deve ser contornado. |
| Desktop e estação coincidem, mas `GetCursorPos` falha | Registrar `GetLastError`, direitos solicitados e estado de sessão. Investigar a ACL efetiva e eventuais restrições locais antes de atribuir a falha à falta de elevação. |

O Windows permite apenas um desktop ativo por window station. UAC no desktop seguro e a tela de logon mudam o desktop de entrada. Hooks instalados em um desktop só observam mensagens destinadas a janelas desse desktop. Por isso, uma sessão de teste deve desarmar a supressão quando o desktop muda. [Desktops](https://learn.microsoft.com/en-us/windows/win32/winstation/desktops), [OpenInputDesktop](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-openinputdesktop)

O diagnóstico do desktop resolve o bloqueio local de acesso ao cursor. Ele não comprova que Raw Input, `WH_MOUSE_LL` e `SendInput` possam garantir supressão sem duplicação ou interações simultâneas. Esses resultados exigem os ensaios físicos previstos no [roteiro de validação](../testing/validacao.md).
