# Comparação de desempenho da V1 e do refinamento visual

## Resultado

Em uma bancada sintética de movimento contínuo, a cadência de submissão do overlay permaneceu próxima entre a V1 e o refinamento. Com alvo de 144 Hz, as medianas de três execuções foram **140,09** e **140,18 submissões/s**, respectivamente. Com alvo de 165 Hz, foram **154,54** e **154,55 submissões/s**. Os percentis 95 da duração de `Overlay::show` variaram entre execuções; estes dados não demonstram mudança conclusiva de latência ou consumo de CPU. A apresentação real pelo compositor e a resposta a mouses físicos não foram medidas.

## Método

- Medição em 5 de dezembro de 2026, no ambiente Windows x64 local, com MSVC otimizado (`/O2 /MD /W4 /WX`).
- A V1 foi extraída de `9962f346:src/overlay.cpp` e `9962f346:src/overlay.hpp` antes do refinamento. Objetos Git: `0ad606e06e4b513ebfd7b832048fdf6e4b0a95e3` e `57dc6f4a425da2b561e381a5e9748df71469aba1`. Os arquivos de referência e os executáveis ficam em `build/polish-qa/`, ignorado pelo Git.
- O mesmo `tests/experiments/overlay_benchmark.cpp`, com caminhos de cabeçalho ajustados no diretório temporário, exercitou as duas versões. Cada execução criou uma janela de overlay fora da área dos monitores e percorreu 480 posições. `QueryPerformanceCounter` mediu cada chamada de `Overlay::show`; `GetThreadTimes` e `GetProcessMemoryInfo` mediram CPU e memória do processo isolado.
- O timer de alta resolução recebeu alvos sintéticos de 144 e 165 Hz. Três processos novos de cinco segundos foram executados para cada versão e frequência. O teste **não** altera a frequência física de nenhum monitor, não lê Raw Input, não sintetiza eventos de mouse e não verifica quadros apresentados pelo DWM.
- O perfil padrão reproduz movimento repetido com o cursor de fallback e opções visuais padrão. O perfil avançado do novo overlay mostra `Mouse 1`, observa a seta do sistema e ativa escala de 150%, opacidade de 80%, contorno de 2 px, sombra e destaque de clique. Essas propriedades são definidas antes do loop; a bancada mede sobretudo reposicionamento após o primeiro desenho, não o custo de redesenhar a aparência a cada evento.

## Amostras

| Overlay | Alvo | Rodada | Submissões/s | Intervalo p95 | `show` p95 | CPU da thread | Memória privada |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| V1 padrão | 144 Hz | 1 | 139,90 | 7,460 ms | 0,501 ms | 3,75% | 1.228 KiB |
| V1 padrão | 144 Hz | 2 | 140,09 | 7,461 ms | 0,603 ms | 5,93% | 1.172 KiB |
| V1 padrão | 144 Hz | 3 | 140,58 | 7,424 ms | 0,639 ms | 6,25% | 1.168 KiB |
| Novo padrão | 144 Hz | 1 | 140,18 | 7,447 ms | 0,612 ms | 6,56% | 1.180 KiB |
| Novo padrão | 144 Hz | 2 | 141,35 | 7,410 ms | 0,668 ms | 7,50% | 1.140 KiB |
| Novo padrão | 144 Hz | 3 | 139,47 | 7,425 ms | 0,841 ms | 8,74% | 1.168 KiB |
| Novo avançado | 144 Hz | 1 | 139,59 | 7,494 ms | 0,652 ms | 6,56% | 1.472 KiB |
| Novo avançado | 144 Hz | 2 | 139,78 | 7,490 ms | 0,790 ms | 6,56% | 1.364 KiB |
| Novo avançado | 144 Hz | 3 | 140,03 | 7,479 ms | 0,738 ms | 6,55% | 1.376 KiB |
| V1 padrão | 165 Hz | 1 | 154,54 | 6,651 ms | 0,750 ms | 7,18% | 1.216 KiB |
| V1 padrão | 165 Hz | 2 | 154,23 | 6,659 ms | 0,731 ms | 8,74% | 1.148 KiB |
| V1 padrão | 165 Hz | 3 | 154,61 | 6,652 ms | 0,742 ms | 7,18% | 1.188 KiB |
| Novo padrão | 165 Hz | 1 | 154,36 | 6,650 ms | 0,742 ms | 8,12% | 1.132 KiB |
| Novo padrão | 165 Hz | 2 | 154,55 | 6,659 ms | 0,507 ms | 7,19% | 1.144 KiB |
| Novo padrão | 165 Hz | 3 | 154,82 | 6,661 ms | 0,537 ms | 7,18% | 1.192 KiB |

`CPU da thread` é o tempo de CPU dessa thread dividido pelo tempo de parede. O desempenho observado da V1 varia significativamente entre processos, inclusive em medições anteriores. Esta amostra curta e sequencial não controla a carga do sistema; não permite concluir melhoria ou regressão de CPU. A memória é a ocupação privada de um processo de benchmark com um overlay, não do MouseSplit completo. O perfil avançado usou mais memória privada nas três rodadas, mas a diferença observada não determina o consumo de uma sessão real com vários cursores.

## Reproduzir e ampliar

O harness original está em `tests/experiments/overlay_benchmark.cpp`. Extraia os dois arquivos da V1 da revisão `9962f346a2f8685c53e70f9b321ac809d74ff4d7` com `git show`, preserve os cabeçalhos para que cada tradução compile contra sua própria versão, e compile os dois executáveis com as mesmas opções MSVC. Execute cada um com `waitable 144 5` e `waitable 165 5`. As linhas CSV brutas desta rodada estão em `build/polish-qa/baseline-runs.csv`, `current-runs.csv` e `enhanced-runs.csv` neste workspace.

Para validar fluidez do produto, ainda é preciso registrar movimento simultâneo de mouses físicos, tempo Raw Input → posição virtual → chamada de overlay → quadro exibido, alternância entre monitores com taxas distintas, cliques e cursores de aplicações reais. Essas medições exigem uma sessão física controlada e instrumentação de apresentação; a bancada acima não as substitui.
