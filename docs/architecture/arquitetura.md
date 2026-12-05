# Arquitetura do MouseSplit

A PoC tem dois objetivos verificáveis em separado. O primeiro é manter posição e limite por coleção Raw Input. O segundo é determinar se bloquear temporariamente a entrada legada e reenviar eventos permite interagir com Explorer, navegador e editor sem duplicação. A segunda hipótese é o portão para a interface de produto e para qualquer alegação de Split funcional. A versão de diagnóstico prepara os ensaios desse portão.

## Abordagens

| Abordagem | Capacidade de entrada | Complexidade, latência e segurança | Compatibilidade e distribuição |
| --- | --- | --- | --- |
| A. User mode | Raw Input fornece identidade e movimentos. Overlays exibem vários cursores. Hook e SendInput podem arbitrar um ponteiro e uma captura compartilhados. | Implementação de menor privilégio e instalação portátil. Há custo de fila, callback e reinjeção. O hook pode ser removido silenciosamente. A latência física segue sem medição. | Escolhida para a PoC. UIPI, desktop seguro, apps que leem Raw Input e perda do hook limitam compatibilidade e simultaneidade. |
| B. Driver-assisted | Um filtro no caminho de cada dispositivo pode preservar e suprimir a origem antes da agregação. Overlays continuam viáveis. | Aumenta impacto de falhas, superfície de segurança e custo de teste. Pode evitar heurísticas e reduzir etapas do fluxo, mas a latência depende da implementação e do retorno a user mode. | Instalação administrativa, assinatura, testes em versões Windows, suporte a transportes e manutenção. A captura e o foco dos aplicativos Win32 seguem compartilhados. |
| C. Híbrida | Motor em user mode com filtro opcional para supressão de origem. Mantém funcionamento nativo como recuperação. | Duas camadas e fronteira privilegiada. Deve validar buffers, limitar acesso ao canal de controle e abrir passagem no driver se o cliente parar de responder. | Pode preservar distribuição portátil para observação. Para a capacidade extra, herda assinatura, instalação e manutenção do filtro. A simultaneidade continua restrita pelo modelo de destino. |
| D. Entrada virtual | VHF pode expor novo HID, que volta ao pipeline do Windows. Um dispositivo virtual de mouse continua sem cursor Win32 próprio. | Driver em kernel mode para VHF, uso de memória e transições extras. Outras APIs de ponteiro representam toque ou caneta e mudam o contrato de interação do alvo. | Requer distribuição compatível com o mecanismo escolhido. Por si só, não resolve a supressão de dispositivos físicos, a captura nem o foco concorrente. |

Uma segunda sessão ou máquina virtual muda a fronteira de isolamento. Pode fornecer uma pilha de entrada e foco por ambiente, mas não atende ao escopo de uma única sessão Win32. Um aplicativo cooperativo pode consumir Raw Input diretamente e modelar múltiplas interações dentro de sua própria UI. [Filtro WDF](https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/mouse-input-wdf-filter-driver-moufiltr/), [VHF](https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/virtual-hid-framework--vhf-), [entrada de mouse](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-mouse-input)

## Fronteiras do protótipo

```text
mouses -> Raw Input -> estado e limites de cada cursor -> overlay
                                    |
                                    v
                       arbitragem do botão e roda
                                    |
                                    v
                   SendInput marcado -> Win32 -> aplicativo

       WH_MOUSE_LL -> bloqueio legado temporário e watchdog
```

- `inventory` obtém `hDevice`, caminho de interface, capacidades e retângulos dos monitores. O handle vale durante a sessão. A PoC encerra diante de uma mudança de topologia relevante.
- `engine` trata coordenadas relativas, absolutas e negativas, limites de monitor e propriedade do arraste. A primeira pressão aceita reserva as ações nativas até a soltura dos botões. Outros cursores continuam se movendo visualmente. Cliques e rodas concorrentes são descartados.
- `overlay` exibe uma janela em camadas por cursor, recortada ao monitor, transparente à entrada e sem ativação.
- `interceptor` separa o hook e o atalho de emergência em uma thread com fila de mensagens, deixando processamento e desenho na thread Win32 do motor.
- `session` mantém o registro Raw Input, os modos, a conversão para `INPUT`, o relógio e o roteiro de saída. Seus eventos são consumidos pela janela `gui` e pela CLI de desenvolvimento.
- `desktop` executa verificações sem mudar window station, desktop ou privilégios. `diagnostic_log` mantém a janela local de eventos e exporta CSV sob comando explícito.

A aplicação não reposiciona o ponteiro nativo durante movimento virtual livre. Na primeira ação, envia posição e evento no mesmo lote. Durante o arraste do proprietário, envia movimentos do ponteiro nativo. O comportamento de ativação, captura, foco e scroll segue a política do Windows e do aplicativo alvo. Aplicativos com acesso direto a Raw Input podem continuar vendo os eventos físicos.

## Stack

| Stack | Avaliação |
| --- | --- |
| C++17 e Win32 | Escolhida para o motor. Acesso direto às estruturas e loops de mensagem, runtime estático e MSVC x64 disponível. A lógica de geometria e arbitragem compila sem Win32. Exige atenção explícita a RAII e layouts ABI. |
| C# e .NET com WPF | Alternativa para a UI Windows após o portão. WPF é maduro e a interface poderia consumir estado por um contrato separado. Para o motor, P/Invoke, marshalling e gestão de callbacks acrescentariam trabalho à PoC. |
| Rust | Alternativa nativa com regras de ownership úteis. Win32 ainda exige fronteiras FFI e chamadas `unsafe`, além de outra toolchain. |
| WinUI 3 | Controles atuais para Windows 11. A entrega precisa considerar o Windows App SDK e o empacotamento. |
| Avalonia | Útil caso a UI precise rodar em outras plataformas. O motor de entrada e seu teste permanecem específicos do Windows. |
| Tauri | WebView e ponte para um motor nativo. Aumenta a superfície de integração sem modificar a capacidade Win32 de entrada. |

[WPF](https://learn.microsoft.com/en-us/dotnet/desktop/wpf/overview), [WinUI 3](https://learn.microsoft.com/en-us/windows/apps/winui/), [Rust para Windows](https://github.com/microsoft/windows-rs), [Avalonia](https://docs.avaloniaui.net/), [Tauri](https://v2.tauri.app/)
