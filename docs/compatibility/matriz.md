# Matriz de compatibilidade

Estado em 28/11/2026: inventário e smoke executados no Windows 11 build 26200, em sessão restrita. Foram enumeradas quatro coleções Raw Input e dois monitores de 1920 × 1080 lado a lado. `--observe --seconds 2` abriu e encerrou overlays e registro sem eventos físicos. `GetCursorPos` falhou com erro 5 e `--switched` recusou ativação com mapeamento completo. `build.cmd --test` passou testes unitários e smoke Win32. `Pendente` indica ausência de ensaio de interação com dois mouses físicos. [Registro de validação](../testing/validacao.md)

| Cenário | Windows 10 | Windows 11 | Evidência requerida |
| --- | --- | --- | --- |
| Enumeração de coleções e monitores | Pendente | Parcial: 4 coleções, 2 monitores em 26200 | Movimento isolado de cada mouse para confirmar identidade física |
| Observação sem supressão | Pendente | Parcial: overlays e registro encerraram, zero eventos físicos | `--observe` no desktop de ensaio com movimento, botões e roda |
| Ativação experimental de `--switched` | Pendente | Bloqueada por `GetCursorPos` erro 5 na sessão restrita | Desktop de entrada acessível, mapeamento completo e T02–T09 |
| Testes unitários e smoke Win32 | Pendente | Aprovado em 26200 | `build.cmd --test` |
| Dois mouses USB e dois monitores | Pendente | Pendente | T01–T06 em aplicativos externos |
| Dispositivos idênticos | Pendente | Pendente | T01 com movimentação isolada e identificadores |
| Receptor wireless | Pendente | Pendente | T01–T04 e reconexão T07 |
| Bluetooth | Pendente | Pendente | T01–T04 e reconexão T07 |
| Touchpad simultâneo | Pendente | Pendente | T01–T04 com origem física confirmada |
| Monitores com resolução mista | Pendente | Pendente | T02, T04 e T05 |
| Monitores com escala DPI mista | Pendente | Pendente | T02, T04 e T05 em pixels físicos |
| Layout vertical e coordenadas negativas | Pendente | Pendente | T02 em todas as bordas |
| Troca do monitor principal | Pendente | Pendente | T07 |
| Desconexão de mouse e monitor | Pendente | Pendente | T07 |
| Suspensão e retomada | Pendente | Pendente | Repetir T01–T06 e T08 após retomada |
| Explorer, navegador e editor | Pendente | Pendente | T04–T06 com vídeo e log |
| IDE | Pendente | Pendente | T04–T06 com aplicativo e versão registrados |
| Tela cheia e jogos | Pendente | Pendente | T10 por título e modo de exibição |
| Aplicativos elevados | Pendente | Pendente | T10 com níveis de integridade registrados |
| Vários cliques, scroll e arrastes simultâneos | Pendente | Pendente | T03–T06 com alvos e ordem observáveis |
| Saída normal e encerramento inesperado | Pendente | Pendente | T08–T09 |

`EnumDisplayMonitors` enumera monitores do desktop virtual e `GetMonitorInfo` fornece seus retângulos. Escala DPI e topologia devem ser registradas na execução, pois coordenadas e retângulos podem mudar entre configurações. [Enumeration and Display Control](https://learn.microsoft.com/en-us/windows/win32/gdi/enumeration-and-display-control), [GetCurrentMonitorTopologyId](https://learn.microsoft.com/en-us/windows/win32/winmsg/winuser/nf-winuser-getcurrentmonitortopologyid)

Os modos devem receber estado próprio por plataforma e configuração. `Native Mode` segue o Windows, `Split Mode` exige G0–G4, `Switched Mode` exige arbitragem demonstrada em T03–T06, e `Multiplex Mode` exige interações concomitantes comprovadas em aplicativos reais. [Protocolo de validação](../testing/validacao.md)

A janela 0.3.0 oferece **Observar**, **Supressão (10 s)** e **Switched (60 s)**. Modos ativos requerem desktop de entrada, mapeamento de todas as coleções e ao menos duas telas. **Ctrl+Alt+F10** encerra o ensaio. Pare a sessão para remapear pelo mapa ou seletor. Multiplex segue sem validação e o Switched descarta interações concorrentes durante um arraste. [Sessão assistida](../testing/sessao-assistida.md)
