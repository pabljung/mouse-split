# Medição da cadência dos cursores

## Escopo e resultado

O teste `tests/experiments/overlay_benchmark.cpp` exercita `Overlay::show` em uma janela fora da área de todos os monitores. A bancada mede **submissões à API Win32** e calcula a espera de pacotes **sintéticos** periódicos de 1.000 Hz. A latência física e os quadros efetivamente exibidos pelo DWM exigem instrumentação própria.

No computador usado nesta execução, o temporizador antigo de 16 ms produziu cerca de 38–39 submissões/s, com intervalo mediano de cerca de 30,5 ms. O temporizador de alta resolução, rearmado após cada submissão, produziu cerca de 59, 137 e 222 submissões/s para alvos de 60, 144 e 240 Hz. O teste isola o efeito da temporização. O temporizador e o custo da submissão ainda acrescentam atraso em relação ao período nominal.

## Ambiente e método

- Windows x64, MSVC 14.50.35717, compilação otimizada `/O2 /MD`, executáveis locais em `build/measurement-baseline/`.
- O inventário do próprio MouseSplit (`--inventory`) nesta máquina informou dois monitores ativos, com 144 Hz e 100 Hz. Os alvos de 60 e 240 Hz da tabela são cenários sintéticos; o benchmark não muda a taxa física dos monitores.
- O código anterior do overlay foi congelado em `build/measurement-baseline/overlay.cpp` e `overlay.hpp` antes das alterações. SHA-256: `5E7C6FD9C057A685EBB8C6070CC949B7C473D4B301A27026E5E1D562A2A22023` e `82D073BEA6C8668B4A29D774B2FA037A6ED6CD1A10F0F11DA5539DAA5BDB9DD5`.
- Cada execução dura 2–4 segundos e cria apenas uma janela do overlay longe do desktop virtual. `QueryPerformanceCounter` registra o início de cada chamada e a duração de `Overlay::show`.
- `baseline`: `SetTimer(nullptr, 1, 16, nullptr)` e `GetMessageW`, uma reprodução **isolada e ociosa** do mecanismo antigo de timer de 16 ms. A sessão antiga processava também Raw Input e outros eventos, portanto esta linha não é uma medição da sua cadência sob movimento físico. `waitable`: `CreateWaitableTimerExW` com `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`, `SetWaitableTimer` relativo e `MsgWaitForMultipleObjectsEx`; prazo calculado com `presentation_period` e `presentation_due` usados pelo agendador novo. O agendador de produção também intercala verificações de saúde e tráfego real de entrada, que este teste não reproduz.
- `show_p95_ms` é o percentil 95 da duração da chamada Win32. `modeled_1khz_p95_ms` é o tempo até a próxima submissão para uma série hipotética de pacotes a 1.000 Hz. Jitter e coalescência da fila real de Raw Input não entram nessa conta.
- `GetThreadTimes`, `GetProcessTimes` e `GetProcessMemoryInfo` são registrados pelo harness. Os tempos de CPU apresentaram variação grande mesmo em 10 segundos no caminho antigo; portanto, **não se conclui uma redução de CPU** a partir destes números. Uma medição de CPU em sessão longa, com movimento físico repetível, ainda é necessária.

## Amostras observadas

| Código do overlay | Timer | Alvo | Submissões/s | Intervalo p50 | Intervalo p95 | `show` p95 | Latência sintética p95 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Anterior | 16 ms | — | 38,7 | 30,81 ms | 34,66 ms | 0,89 ms | 29,85 ms |
| Anterior | Alta resolução | 60 Hz | 59,4 | 16,94 ms | 17,22 ms | 0,94 ms | 16,08 ms |
| Anterior | Alta resolução | 100 Hz | 97,5 | 10,28 ms | 10,54 ms | 0,87 ms | 9,82 ms |
| Anterior | Alta resolução | 144 Hz | 136,7 | 7,37 ms | 7,51 ms | 0,82 ms | 6,97 ms |
| Anterior | Alta resolução | 240 Hz | 219,8 | 4,60 ms | 4,80 ms | 0,92 ms | 4,35 ms |
| Atual | Alta resolução | 60 Hz | 59,4 | 16,94 ms | 17,27 ms | 0,77 ms | 16,08 ms |
| Atual | Alta resolução | 100 Hz | 96,7 | 10,42 ms | 10,63 ms | 0,75 ms | 9,84 ms |
| Atual | Alta resolução | 144 Hz | 138,4 | 7,24 ms | 7,50 ms | 0,81 ms | 6,88 ms |
| Atual | Alta resolução | 165 Hz | 159,1 | 6,28 ms | 6,59 ms | 0,79 ms | 5,97 ms |
| Atual | Alta resolução | 240 Hz | 222,6 | 4,56 ms | 4,79 ms | 0,66 ms | 4,30 ms |

Cada linha acima é uma execução curta individual, não uma média de repetição. O overlay atual tem cache de imagem e atualiza a posição sem repintar quando sua identidade e forma não mudam. A amostra de `show` contém predominantemente essas movimentações e uma renderização inicial. A variação entre execuções e a carga do sistema não foram controladas; diferenças pequenas entre linhas não são conclusivas.

Uma rodada adicional com as mesmas versões compiladas, incluindo as duas frequências informadas pelo inventário local, está preservada como CSV bruto em `build/measurement-baseline/results-2026-12-05.csv` neste workspace (artefato ignorado pelo Git). Nessa rodada, foram observadas 38,8 submissões/s no timer antigo e, no overlay atual, 97,5/s a 100 Hz, 138,2/s a 144 Hz e 157,7/s a 165 Hz.

Em duas execuções adicionais de 10 segundos com o overlay anterior e timer antigo, o processo consumiu **5,46%** e **0,16% de um núcleo**, com memória privada de **1.176 KiB** em ambas. Com o overlay atual e timer de alta resolução a 144 Hz, duas execuções de 10 segundos mediram **5,93%** e **7,34% de um núcleo**, com **1.304** e **1.296 KiB** privados. O working set no último par ficou em aproximadamente **7,0 MiB**, comparado a **6,85 MiB** do overlay anterior. São processos de benchmark isolados, cada um com uma janela fora da tela, não o consumo do MouseSplit completo. A dispersão do tempo de CPU do baseline impede uma comparação confiável de eficiência entre versões; a memória privada difere em cerca de 120 KiB nessas amostras.

## Reproduzir

Salve uma versão anterior de `src/platform/win32/overlay.cpp` e `src/platform/win32/overlay.hpp` em `build/measurement-baseline/`. No prompt MSVC x64, a partir da raiz:

```bat
cl /nologo /std:c++17 /permissive- /utf-8 /W4 /WX /EHsc /O2 /MD /DUNICODE /D_UNICODE /DNOMINMAX /DBASELINE_OVERLAY /Fe:build\measurement-baseline\overlay-benchmark-baseline.exe tests\experiments\overlay_benchmark.cpp build\measurement-baseline\overlay.cpp /link user32.lib gdi32.lib psapi.lib
cl /nologo /std:c++17 /permissive- /utf-8 /W4 /WX /EHsc /O2 /MD /DUNICODE /D_UNICODE /DNOMINMAX /Fe:build\measurement-baseline\overlay-benchmark-current.exe tests\experiments\overlay_benchmark.cpp src\platform\win32\overlay.cpp /link user32.lib gdi32.lib psapi.lib
build\measurement-baseline\overlay-benchmark-baseline.exe baseline 60 4
build\measurement-baseline\overlay-benchmark-baseline.exe waitable 144 4
build\measurement-baseline\overlay-benchmark-current.exe waitable 144 4
```

O argumento de Hz no modo `baseline` não altera seu timer fixo; é obrigatório apenas para manter uma interface de linha de comando igual. Os números variam com o temporizador e a carga da máquina. Execute várias rodadas alternadas, relate mediana e dispersão e guarde o CSV bruto antes de comparar máquinas ou versões.

## Validação física pendente

1. Confirmar taxa de atualização **ativa** por monitor e capturar o intervalo de submissão por dispositivo e monitor durante movimento real de dois mouses, incluindo troca de monitor.
2. Medir apresentação efetiva com ferramenta de captura/telemetria do compositor apropriada e, se possível, câmera de alta velocidade; separar tempo Raw Input → estado virtual → `Overlay::show` → quadro exibido.
3. Medir CPU e memória em repouso, movimento intenso e sessões prolongadas; registrar versão do Windows, hardware, polling rate, refresh rate, DPI e configuração da sessão.
4. Verificar perda/coalescência de eventos e fluidez subjetiva com os monitores físicos de 60/144/165/240 Hz. O benchmark sintético não demonstra esses cenários.
