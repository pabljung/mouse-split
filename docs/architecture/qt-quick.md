# Interface Qt Quick

O executável desktop usa Qt Quick Controls e componentes QML próprios em Segoe UI. Foi avaliado o estilo FluentWinUI3. A implementação usa Basic como fundação para controlar estados, espaçamentos e contraste com os mesmos componentes nos dois temas. A organização de dispositivos e configurações em painéis simples toma como referência o Galaxy Buds para Windows. [Estilos Qt Quick Controls](https://doc.qt.io/qt-6.8/qtquickcontrols-styles.html) · [Galaxy Buds para Windows](https://www.samsung.com/uk/support/mobile-devices/how-to-connect-samsung-galaxy-buds-series-to-a-laptop-to-listen-to-music/)

| Camada | Responsabilidade |
| --- | --- |
| Motor | [`src/core/`](../../src/core) contém a geometria de monitores, as posições virtuais e as regras de roteamento e arbitragem. |
| Integração Win32 | [`src/platform/win32/`](../../src/platform/win32) controla a sessão de entrada, o inventário, o hook, os overlays e a gravação das preferências. |
| Aplicação | [`src/application/`](../../src/application) coordena a captura passiva, as sessões, os perfis e os diagnósticos. A captura passiva retorna após o fim do worker. |
| Interfaces | [`src/frontends/`](../../src/frontends) reúne a CLI, a janela Win32 legada e a interface Qt. No frontend Qt, a ponte C++ publica os modelos usados pelo QML. |
| QML | [`src/frontends/qt/qml/`](../../src/frontends/qt/qml) guarda a janela principal, os controles compartilhados em `controls/`, a prévia do cursor em `appearance/` e a página de diagnóstico em `pages/`. O mapa projeta os retângulos físicos do desktop, inclusive origens negativas e monitores verticais. |

Os manifestos e recursos do executável ficam em [`assets/windows/`](../../assets/windows). Os testes automatizados ficam em [`tests/`](../../tests) e as bancadas de investigação ficam em [`tests/experiments/`](../../tests/experiments).

A inscrição de Raw Input para a classe de mouse pertence ao controlador passivo ou à sessão em um mesmo processo. A transição usa a fila Win32. A ponte agrupa notificações para evitar repintura por pacote e ativa atualizações periódicas durante a sessão ou enquanto o diagnóstico está aberto. A janela principal e o loop de captura ativo executam em threads distintas. [RegisterRawInputDevices](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerrawinputdevices)

Na migração, a janela Win32 foi mantida para testar a extração do controlador. O alvo Qt é o padrão do CMake e do ZIP portátil. A confirmação física da transferência de captura, do gesto de associação e do comportamento com dois mouses permanece no [roteiro assistido](../testing/sessao-assistida.md).

## Acesso e apresentação dos cursores

O perfil guarda permissões por identidade de monitor. O estado da aplicação resolve essas identidades para os índices disponíveis e envia um conjunto de retângulos físicos por dispositivo ao motor. Movimentos relativos atravessam regiões autorizadas que se tocam ou se sobrepõem. Lacunas e telas excluídas bloqueiam a travessia. Um dispositivo absoluto pode selecionar diretamente uma posição autorizada e tem as coordenadas fora da região limitadas ao ponto permitido mais próximo. A alteração de perfis e permissões entra em vigor ao iniciar outra sessão. Uma mudança de topologia encerra a sessão ativa e devolve a captura ao controlador passivo.

O trabalhador Win32 usa um timer de espera de alta resolução para acordar quando houver uma apresentação pendente ou uma checagem de segurança. Cada cursor é agendado pela taxa nominal do monitor onde está. A fila de Raw Input continua sendo drenada enquanto o overlay aguarda. O Windows decide quando cada atualização chega efetivamente à tela. As métricas do aplicativo terminam na submissão da janela. [Timer de alta resolução](https://learn.microsoft.com/windows/win32/api/synchapi/nf-synchapi-createwaitabletimerexw) · [Taxa nominal do monitor](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-devmodea)

Em **Separar mouses**, o ponteiro do Windows preserva o formato e o hotspot definidos pela aplicação que recebe a interação. Após identificar o mouse em uso, o MouseSplit desenha um marcador colorido ao lado do ponteiro. Um cursor virtual pode reutilizar a forma observada quando ainda está naquela posição. Em posições sem uma amostra válida, usa uma seta colorida. O Windows expõe apenas o estado global do ponteiro. Cursores animados, personalizados e o formato exato em regiões inativas dependem da aplicação. Cliques, roda e arrastes seguem pelo ponteiro compartilhado. [Estado do ponteiro Win32](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getcursorinfo)

## Personalização visual

O perfil guarda a aparência de cada mouse junto das preferências existentes. Os campos adicionais são opcionais na leitura de perfis antigos. A ponte Qt valida e salva o rascunho do editor, e a sessão cria um snapshot da aparência para seus overlays. Reiniciar a sessão aplica a configuração salva. A prévia QML reage localmente a cada ajuste.

O estilo escolhido define o desenho de fallback e o marcador do mouse que conduz o ponteiro nativo. Quando existe uma forma de janela observada e válida, o overlay usa seu hotspot e mantém as opções de cor, escala, opacidade e contorno. A posição automática do rótulo considera a área disponível. O destaque de clique é optativo e tem um vencimento no temporizador da sessão. O overlay reutiliza o desenho entre movimentos quando as propriedades visuais permanecem iguais.

Os controles QML compartilham a paleta e as durações de animação. As notificações recebem eventos da ponte após operações confirmadas ou alterações de inventário. Os eventos de movimento continuam chegando pelo controlador nativo. [Medição comparativa do overlay](../testing/polish-performance.md)
