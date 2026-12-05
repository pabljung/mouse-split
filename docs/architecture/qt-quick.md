# Interface Qt Quick

O executável desktop usa Qt Quick Controls e componentes QML próprios em Segoe UI. Foi avaliado o estilo FluentWinUI3. A implementação usa Basic como fundação para controlar estados, espaçamentos e contraste com os mesmos componentes nos dois temas. A organização de dispositivos e configurações em painéis simples toma como referência o Galaxy Buds para Windows. [Estilos Qt Quick Controls](https://doc.qt.io/qt-6.8/qtquickcontrols-styles.html) · [Galaxy Buds para Windows](https://www.samsung.com/uk/support/mobile-devices/how-to-connect-samsung-galaxy-buds-series-to-a-laptop-to-listen-to-music/)

| Camada | Responsabilidade |
| --- | --- |
| Motor e CLI | `session.cpp`, `engine.cpp` e `overlay.cpp` mantêm o processamento nativo, os hooks, os cursores e a parada de emergência. |
| Controlador nativo | `controller.cpp` recebe mensagens em uma janela Win32 oculta, enumera entradas e monitores e transfere a captura ao worker da sessão. A inscrição passiva é reativada após o worker encerrar. |
| Estado da aplicação | `workspace.cpp` mantém associações, preferências, perfis, inventário para os comandos, resultados e métricas do diagnóstico. |
| Ponte Qt | `qt_bridge.cpp` publica um modelo de dispositivos com estados por linha e snapshots de monitores. Converte comandos QML para o estado C++ e integra bandeja e diálogo nativo de exportação. |
| Visual | `qml/Main.qml` organiza mapa, mouses, configurações e diagnóstico. O mapa projeta os retângulos físicos do desktop, inclusive origens negativas e monitores verticais. |

A inscrição de Raw Input para a classe de mouse pertence ao controlador passivo ou à sessão em um mesmo processo. A transição usa a fila Win32. A ponte agrupa notificações para evitar repintura por pacote e ativa atualizações periódicas durante a sessão ou enquanto o diagnóstico está aberto. A janela principal e o loop de captura ativo executam em threads distintas. [RegisterRawInputDevices](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerrawinputdevices)

Na migração, a janela Win32 foi mantida para testar a extração do controlador. O alvo Qt é o padrão do CMake e do ZIP portátil. A confirmação física da transferência de captura, do gesto de associação e do comportamento com dois mouses permanece no [roteiro assistido](../testing/sessao-assistida.md).

## Acesso e apresentação dos cursores

O perfil guarda permissões por identidade de monitor. O estado da aplicação resolve essas identidades para os índices disponíveis e envia um conjunto de retângulos físicos por dispositivo ao motor. Movimentos relativos atravessam regiões autorizadas que se tocam ou se sobrepõem. Lacunas e telas excluídas bloqueiam a travessia. Um dispositivo absoluto pode selecionar diretamente uma posição autorizada e tem as coordenadas fora da região limitadas ao ponto permitido mais próximo. A alteração de perfis e permissões entra em vigor ao iniciar outra sessão. Uma mudança de topologia encerra a sessão ativa e devolve a captura ao controlador passivo.

O trabalhador Win32 usa um timer de espera de alta resolução para acordar quando houver uma apresentação pendente ou uma checagem de segurança. Cada cursor é agendado pela taxa nominal do monitor onde está. A fila de Raw Input continua sendo drenada enquanto o overlay aguarda. O Windows decide quando cada atualização chega efetivamente à tela. As métricas do aplicativo terminam na submissão da janela. [Timer de alta resolução](https://learn.microsoft.com/windows/win32/api/synchapi/nf-synchapi-createwaitabletimerexw) · [Taxa nominal do monitor](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-devmodea)

Em **Separar mouses**, o ponteiro do Windows preserva o formato e o hotspot definidos pela aplicação que recebe a interação. Após identificar o mouse em uso, o MouseSplit desenha um marcador colorido ao lado do ponteiro. Um cursor virtual pode reutilizar a forma observada quando ainda está naquela posição. Em posições sem uma amostra válida, usa uma seta colorida. O Windows expõe apenas o estado global do ponteiro. Cursores animados, personalizados e o formato exato em regiões inativas dependem da aplicação. Cliques, roda e arrastes seguem pelo ponteiro compartilhado. [Estado do ponteiro Win32](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getcursorinfo)
