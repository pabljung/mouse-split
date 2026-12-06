# Experimento de mensagens diretas em dois controles Win32

Em 28/11/2026, executamos [win32-multiplex.cpp](../../tests/experiments/win32-multiplex.cpp) no Windows 11 build 26200, em um desktop de teste. O programa cria duas janelas superiores, cada uma com um controle EDIT multilinha padrão, e envia mensagens apenas aos próprios HWNDs. Ele não registra Raw Input, hook ou driver e não injeta entrada no fluxo global. O objetivo é medir comandos endereçados ao controle e o resultado de dois arrastes de mouse sobrepostos.

## Reprodução

No terminal x64 Native Tools for Visual Studio, compile tests/experiments/win32-multiplex.cpp em C++17 com MSVC, user32.lib e gdi32.lib, usando /W4 /WX. O comando completo é `cl /nologo /std:c++17 /permissive- /utf-8 /W4 /WX /EHsc /MT /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 /Fe:build\win32-multiplex.exe tests\experiments\win32-multiplex.cpp /link user32.lib gdi32.lib`. Depois execute `build\win32-multiplex.exe`.

O processo imprime a seleção de caracteres de cada caixa, a janela que detém a captura e a primeira linha visível depois de rolagem direta. Sai com código 1 se o controle recusar seleção ou rolagem independente. As posições de caracteres são convertidas em coordenadas internas por EM_POSFROMCHAR. EM_GETSEL lê o estado final de cada controle. GetCapture e GetFocus leem os estados da thread do teste. [EM_POSFROMCHAR](https://learn.microsoft.com/en-us/windows/win32/controls/em-posfromchar), [EM_GETSEL](https://learn.microsoft.com/en-us/windows/win32/controls/em-getsel), [GetCapture](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getcapture)

## Resultado observado

| Medição | Resultado |
| --- | --- |
| EM_SETSEL em A e B | A reteve seleção 0–5. B reteve seleção 6–11. |
| WM_LBUTTONDOWN em A | GetCapture apontou para A. |
| WM_LBUTTONDOWN em B, antes de soltar A | GetCapture passou a apontar para B. |
| Movimento de arraste enviado a ambos | A ficou em 0–0. B alcançou 6–18. |
| WM_LBUTTONUP em A | A captura permaneceu em B. |
| WM_LBUTTONUP em B | A captura foi liberada. |
| Foco antes e depois | Nenhum controle tinha foco no início. B tinha foco ao final. |
| WM_VSCROLL direto | A avançou duas linhas. B avançou cinco. |

O sucesso de EM_SETSEL e WM_VSCROLL mostra que um programa que conhece os HWNDs e os contratos dos controles pode alterar estados internos separadamente. O resultado dos arrastes mostra o efeito do modelo único de captura do mouse: o segundo EDIT assumiu a captura e o primeiro arraste perdeu a continuidade. O Windows documenta que só uma janela por vez captura o mouse e que a captura plena depende da janela em primeiro plano. [SetCapture](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setcapture), [About Edit Controls](https://learn.microsoft.com/en-us/windows/win32/controls/about-edit-controls)

Esse ensaio não mede simultaneidade física. As mensagens são enviadas em sequência por uma thread e os alvos pertencem ao mesmo processo. Ele demonstra uma possibilidade restrita de automação de controles conhecidos e um conflito concreto na simulação de dois arrastes por mensagens de mouse padrão. A seleção e a rolagem por comandos próprios do controle exigem conhecer o tipo, a estrutura e as regras da aplicação. O teste não estabelece compatibilidade com Explorer, navegadores, IDEs, jogos, aplicativos de integridade superior ou janelas de outro processo. PostMessage está sujeito a UIPI, e mensagens privadas de outro processo exigem acordo de marshalling. [PostMessage](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-postmessagew)

## Consequência para a arquitetura

Um futuro modo de compatibilidade pode oferecer adaptadores opt-in para aplicativos com comandos documentados ou API de automação apropriada, com provas individuais de clique, rolagem e arraste. Para cada alvo, a aceitação precisa ser a ação observada no aplicativo, com foco, seleção, captura e recuperação. Esta experiência fornece somente uma hipótese de integração para controles Win32 conhecidos.

Um filtro de mouse no caminho de dispositivo poderia preservar origem e supressão antes do fluxo Win32, mas não altera a regra de uma captura por vez que foi exercitada aqui. A documentação de DirectInput orienta usar WM_INPUT para ler mouses individuais, sem oferecer duas capturas Win32. A Microsoft documenta filtros de mouse com Moufiltr e recomenda os frameworks de driver. A documentação de UMDF informa que ele não serve para class filter, o que limita essa alternativa para o ponto de intercepção da classe de mouse. [DirectInput](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee417804%28v%3Dvs.85%29), [Moufiltr](https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/keyboard-and-mouse-hid-client-drivers), [UMDF Filter Driver](https://learn.microsoft.com/en-us/windows-hardware/drivers/wdf/installing-a-umdf-filter-driver)
