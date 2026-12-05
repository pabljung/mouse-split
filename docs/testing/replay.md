# Reprodução determinística de entrada

O `InputModel` mantém estado por fonte sem fazer chamadas Win32. Recebe deltas relativos ou coordenadas absolutas normalizadas, aplica sensibilidade em milésimos, limita a posição ao retângulo associado e entrega um plano de ações para o mesmo `Router` usado pelo motor. O chamador informa quantas ações foram efetivamente inseridas por meio de `commit`. Assim, uma inserção parcial mantém somente as pressões de botão que já foram confirmadas. O modelo opera em **pixels físicos do desktop virtual**. Escala DPI aparece na aquisição da geometria Win32, fora deste modelo.

O reprodutor interpreta um trace textual com relógio em microssegundos e sequência por fonte. O relógio não pode retroceder. Sequências não nulas repetidas e antigas são classificadas separadamente. A sequência `0` serve para uma captura ao vivo sem contador do dispositivo e passa sem filtro de ordenação. Cada linha aceita no máximo 1024 bytes, e a leitura padrão aceita até 1.000.000 de registros.

```text
# tempo_us comando argumentos
0 sample 0 1 0 0 3 0 1 0 0 0
125 sample 1 1 0 0 -2 4 0 0 120 0
250 sample 0 2 0 0 2 0 0 1 0 0
375 disconnect 1
500 bounds 0 -1600 -900 0 0
625 desktop -1600 -900 1920 1080 0 0 1920 1080
750 reconnect 1
875 dispatch_partial 1
1000 dispatch_fail
1125 hook_lost
```

Para `sample`, os campos são `device sequence absolute virtual_desktop x y down_mask up_mask wheel horizontal_wheel`. Os índices de dispositivo começam em zero. `absolute` e `virtual_desktop` usam `0` ou `1`. As máscaras de botão usam os cinco bits definidos em `Button`, com esquerda no bit 0. `wheel` e `horizontal_wheel` têm delta assinado. `bounds` e `desktop` usam `left top right bottom`, com direita e inferior excluídas. `desktop` inclui em seguida os quatro limites do monitor primário. `dispatch_partial N` limita a próxima inserção simulada a `N` ações. `dispatch_fail` faz falhar os envios seguintes. `hook_lost` sinaliza perda simulada do hook.

`write_trace` serializa os mesmos registros, permitindo que uma captura do motor real seja reproduzida depois. A captura pode conter identificador de fonte, instante, movimento e transições de botão. Traces de uso real podem revelar hábitos e coordenadas do usuário. Armazene e compartilhe somente com consentimento e revisão.

## Cobertura automatizada

O teste `tests/replay_test.cpp` exercita movimento relativo e absoluto em três monitores com coordenadas negativas, independência de posições, sensibilidade fracionária, inversão de botões, bloqueio por borda, desconexão durante arraste, reconexão, alteração do desktop, sequência duplicada ou antiga, disputa de clique e roda, falha do despachante, inserção parcial e perda simulada do hook. O trace é serializado, lido novamente e comparado por resumo determinístico. Cinco cargas de um segundo com três fontes usam taxas de 125, 500, 1000, 4000 e 8000 Hz.

Na medição local em MSVC x64 otimizado, duas execuções do caso de 8000 Hz × 3 fontes processaram 24.000 pacotes do modelo em 0,98 ms e 1,43 ms. O teste exclui transporte HID, filas do Windows, renderização, hooks, `SendInput` e aplicativos de destino. A duração de cada taxa é impressa a cada execução, sem limiar temporal de aprovação. O critério automático é preservar a contagem e o estado determinístico.

O teste de integração Win32 `tests/smoke.cmd` usa inventário e uma sessão de observação sem eventos físicos, além de inicializar a GUI. Os resultados do replay são **simulação de lógica**. Eles não validam supressão do evento nativo, entrega de clique ao aplicativo, simultaneidade Win32 nem recuperação após uma perda real do hook. O roteiro físico continua em [sessão assistida](sessao-assistida.md).
## Captura na CLI

Abra a CLI do pacote no desktop de entrada para receber pacotes de dispositivos. A captura funciona em **Observar** e registra coordenadas iniciais, associação, tempo monotônico de recepção e sequência de software. Captura até 250.000 pacotes vinculados a uma coleção conhecida e escreve o arquivo ao terminar. Uma captura truncada marca o cabeçalho e retorna código 2. A sessão em desktop isolado produz apenas o inventário inicial quando nenhum pacote chega.

```powershell
.\MouseSplit-cli.exe --observe --seconds 10 --trace entrada.trace
.\MouseSplit-cli.exe --replay entrada.trace
```

A sequência é atribuída depois de o adaptador receber um pacote. Raw Input não fornece uma sequência de hardware que permita identificar perda ou duplicação anterior a esse ponto. Os testes de sequência validam somente os dados dirigidos ao modelo. A reprodução da captura passiva simula decisões de arbitragem, que podem diferir das decisões feitas durante um Switched físico.
