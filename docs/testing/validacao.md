# Validação do MouseSplit

Estado em 28/11/2026: inventário e smoke Win32 executados no Windows 11 build 26200. Os testes unitários de geometria, limites e arbitragem passaram com `build.cmd --test`. Nenhum caso T01–T10 foi executado com dois mouses físicos identificados por movimento e interação em aplicativos externos. Um resultado só passa a **aprovado** quando há registro da configuração, versão do executável, observação e evidência reproduzível.

## Protótipo disponível para ensaio

Na pasta `build`, `MouseSplit.exe --inventory` enumera coleções Raw Input e monitores. `--inventory --details` acrescenta os caminhos de dispositivo. `MouseSplit.exe --observe [--map MOUSE:DISPLAY ...] [--seconds N]` exibe cursores virtuais e registra eventos sem bloquear a entrada nativa. Os índices de mouse e monitor começam em 1 e vêm da execução atual de `--inventory`. Sem `--map`, o modo de observação distribui as coleções entre os monitores. Sua duração aceita de 1 a 3600 segundos.

`MouseSplit.exe --switched --map 1:1 --map 2:2 ... --seconds N` é opt-in experimental, exclusivamente para um desktop de ensaio local com mecanismo de recuperação acessível. Exige pelo menos duas coleções de mouse, dois monitores distintos e mapeamento de **todos** os índices de mouse enumerados. A duração aceita de 1 a 60 segundos. Encerrar com `Ctrl+Alt+F10`, `Ctrl+C` ou pelo prazo configurado. Para reassociar, encerrar a sessão e iniciar outra com os novos `--map`. Cliques e scroll concorrentes durante a posse de outro dispositivo são descartados pela arbitragem atual, então esse modo não satisfaz interação simultânea plena. [Implementação da CLI](../../src/frontends/cli/main.cpp), [Arbitragem](../../src/core/engine.cpp)

O protótipo recusa ativação de `--switched` quando não consegue confirmar desktop de entrada ativo, acesso ao cursor nativo, cursor sem restrição, botões liberados e geometria válida. Nesta sessão restrita, `GetCursorPos` falhou com erro 5 e `--switched` recusou ativação, mesmo com mapeamento completo. Esse bloqueio preservou a entrada nativa e impediu testar a supressão e o roteamento de ações. [Implementação da verificação](../../src/frontends/cli/main.cpp)

## Ambiente e registro de evidência

Registrar para cada sessão o build do Windows, versão do MouseSplit, modo ativo, privilégios do processo, identificadores e transportes dos mouses, frequência de polling quando conhecida, modelo e disposição dos monitores, resolução, escala, monitor principal, aplicativo alvo e seu nível de integridade. Salvar log local com timestamps monotônicos, identificador do dispositivo, tipo de evento, posição por dispositivo, decisão de roteamento, resultado da injeção e mudança de modo. O log deve omitir conteúdos digitados e demais dados pessoais.

Os identificadores de `GetRawInputDeviceList` e `GetRawInputDeviceInfo` devem ser comparados antes e depois de desconexões. `WM_INPUT_DEVICE_CHANGE` exige registro com `RIDEV_DEVNOTIFY`. A enumeração não prova que dois caminhos de dispositivo correspondem a dois mouses físicos independentes, portanto confirmar cada um com movimento isolado. [Raw Input](https://learn.microsoft.com/en-us/windows/win32/inputdev/raw-input), [WM_INPUT_DEVICE_CHANGE](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-input-device-change)

Usar dois monitores estendidos e dois mouses comprovadamente distintos. Preparar um editor de texto comum, navegador e Explorer em janelas separadas. Capturar vídeo mostrando os dois monitores e as mãos nos mouses, além do log local. Registrar as coordenadas do desktop virtual em pixels físicos. Repetir testes relevantes em Windows 10 e Windows 11 quando ambos estiverem disponíveis.

## Portões de aceitação

| Portão | Critério objetivo | Estado |
| --- | --- | --- |
| G0 — inventário | Dois dispositivos físicos são distinguidos por movimento, botões e roda, e dois monitores são enumerados com retângulos coerentes. | Pendente |
| G1 — independência espacial | Após mover A, a posição armazenada de B permanece igual, e vice-versa. Cada posição é limitada ao retângulo do monitor associado em pixels físicos. | Pendente |
| G2 — interação externa | Cliques, roda e arraste de A e B operam em Explorer, navegador e editor nas janelas e monitores associados. O alvo recebe uma única ação observável por gesto. | Pendente |
| G3 — arbitragem | Com movimentos intercalados e simultâneos, nenhuma ação é encaminhada para a posição de outro mouse. Pressão e soltura chegam ao mesmo fluxo de arraste. | Pendente |
| G4 — recuperação | Atalho de emergência pelo teclado, desativação e saída restauram imediatamente os mouses. A terminação inesperada também deixa a entrada utilizável. | Pendente |
| G5 — compatibilidade | DPI misto, coordenadas negativas, troca de monitor principal, hotplug, suspensão e retorno são exercitados e registrados. | Pendente |

**Decisão de produto:** `Split Mode` só pode ser chamado funcional após G0–G4 aprovados em Windows 10 e 11, com registro explícito dos casos de G5 ainda pendentes. `Multiplex Mode` requer prova adicional de duas interações úteis concomitantes em aplicativos externos. Uma segunda imagem de cursor sem interação própria não o aprova.

G0 tem evidência **parcial** de enumeração: quatro coleções Raw Input e dois monitores 1920 × 1080 lado a lado, em `[0,0 → 1920,1080)` e `[1920,0 → 3840,1080)`. Ainda falta demonstrar a correspondência das coleções com mouses físicos por movimento, botão e roda.

## Casos manuais mínimos

| ID | Ação | Resultado esperado e evidência | Estado |
| --- | --- | --- | --- |
| T01 | Em modo nativo, mover somente A, depois somente B, clicar e rolar cada um. Repetir com dois exemplares do mesmo modelo quando disponíveis. | Log associa eventos de movimento, botão e roda ao dispositivo correto. Capturar identificadores e vídeo. | Pendente |
| T02 | Associar A ao monitor esquerdo e B ao direito. Mover A até cada borda, depois B. Repetir com monitor acima/abaixo e com origem negativa. | Posições independentes permanecem dentro dos retângulos corretos. Bordas e cantos são alcançáveis sem salto. Logar coordenadas antes e depois de cada borda. | Pendente |
| T03 | Alternar movimento A/B rapidamente por 60 segundos e movimentar ambos por 60 segundos. | A posição de cada cursor segue apenas seu dispositivo. Nenhum movimento aparece no monitor errado. Capturar vídeo de mãos e telas mais trilha de eventos. | Pendente |
| T04 | Clicar, fazer duplo clique, usar botão direito e rolar em Explorer, navegador e editor, alternando A/B. | Cada gesto produz exatamente uma ação observável no alvo correto. Registrar contagem de gestos e ações por alvo, pois mensagens de movimento podem ser combinadas pelo Windows. | Pendente |
| T05 | Arrastar arquivo no Explorer e selecionar texto no editor com A, depois com B. Intercalar movimento do outro mouse durante o arraste. | O arraste não troca de alvo ou de botão pressionado. Registrar resultado, foco, captura e eventuais cancelamentos. | Pendente |
| T06 | Clicar com A enquanto B está em outra janela, depois inverter. | Ativação, foco e alvo final seguem o gesto correspondente. Documentar aplicativos e sequência exata. | Pendente |
| T07 | Desconectar e reconectar A, depois o monitor associado. Trocar monitor principal. | O sistema entra em estado seguro, refaz inventário e exige ou recupera associação conforme política implementada. Nunca deixa o cursor restrito a um retângulo inválido. | Pendente |
| T08 | Em `--switched`, acionar `Ctrl+Alt+F10` apenas pelo teclado. Repetir com `Ctrl+C` e término pelo prazo. | Movimento e clique nativos voltam em todos os mouses. Restrições de cursor e hooks são liberados. Verificar `GetClipCursor` e uso do sistema. | Pendente |
| T09 | Encerrar o processo à força durante movimento e durante arraste, sem alterar drivers ou dispositivos. | Controle nativo retorna e não persiste bloqueio de cursor. Registrar se botão solto é necessário, tempo de recuperação e comportamento de outros processos. | Pendente |
| T10 | Executar alvos comuns em tela cheia, jogo, janela elevada e área de trabalho segura somente quando houver ambiente de teste apropriado. | Registrar suporte por alvo. Qualquer falha observada é limitação de compatibilidade e impede afirmar suporte universal. | Pendente |

O hook de mouse de baixo nível pode ser removido silenciosamente após timeout. Medir a saúde dele por evidência comportamental, especialmente após carga alta e suspensão. `SendInput` está sujeito a UIPI, então o caso com aplicativo elevado deve indicar a integridade do MouseSplit e do alvo. [LowLevelMouseProc](https://learn.microsoft.com/en-us/windows/win32/winmsg/lowlevelmouseproc), [SendInput](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput)

## Medições de desempenho e duplicação

Executar séries de 5 minutos em repouso e 5 minutos de movimento intenso por dispositivo, mais uma sessão de 8 horas quando G0–G4 estiverem estáveis. Registrar taxa de polling declarada e observada, CPU e memória do processo, quantidade de eventos Raw Input por dispositivo, eventos processados, falhas de leitura, fila máxima, eventos sintetizados, callbacks do hook, latência da recepção até renderização e até ação observável. Informar mediana, p95, p99, tamanho da amostra, relógio e instrumentação. Tratar perda e duplicação por identificadores de evento e transições de botão. Não inferir perda comparando diretamente número de mensagens `WM_MOUSEMOVE` com número de pacotes Raw Input.

Para medir latência física até ação, usar equipamento externo ou vídeo de alta velocidade que mostre o acionamento e a tela. A diferença entre timestamps internos mede somente etapas internas. Em dispositivos de 1000 Hz ou mais, observar acúmulo de mensagens e a leitura correta do evento atual antes de drenar o buffer. [Using Raw Input](https://learn.microsoft.com/en-us/windows/win32/inputdev/using-raw-input), [Raw Input Overview](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-raw-input)

## Resultado da execução

| Data | Build | Hardware | Casos | Resultado | Evidência | Falhas e correções |
| --- | --- | --- | --- | --- | --- | --- |
| 28/11/2026 | Windows 11 26200 | Quatro coleções Raw Input, dois monitores 1920 × 1080 | Inventário | Aprovada enumeração de coleções e retângulos. Identidade física pendente. | `build/smoke-inventory.log` | Nenhuma falha de enumeração observada. |
| 28/11/2026 | Windows 11 26200 | Mesma sessão restrita | `--observe --seconds 2` | Registro e overlays abriram e encerraram. Nenhum evento físico observado. | Execução local de observação | `GetCursorPos` retornou erro 5. |
| 28/11/2026 | Windows 11 26200 | Mesma sessão restrita | `--switched` com mapeamento completo | Ativação recusada por pré-condição de cursor. Supressão e ações externas não testadas. | Diagnóstico de ativação | Repetir em desktop de ensaio acessível. |
| 28/11/2026 | Windows 11 26200 | Mesmo ambiente | `build.cmd --test` | Testes unitários de geometria negativa, clamp e arbitragem, além do smoke Win32, passaram. | `build/smoke-inventory.log`, `build/smoke-observe.log` e saída do comando | Smoke de observação registrou zero eventos físicos. |
| Pendente | Windows 10 e 11 | Dois mouses físicos e dois monitores | T01–T10 | Não executado | Pendente | Necessário ensaio local com interação real. |

