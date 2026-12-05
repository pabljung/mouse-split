# Medições do MouseSplit 0.3.0

Host Windows 11 build 26200, MSVC x64, compilação `/O2`. Execute `build.cmd --test` para reproduzir a simulação e o teste de concorrência. Os tempos abaixo são amostras de uma execução local. Não há controle de afinidade, política de energia ou carga concorrente do host.

## Replay de três fontes

O teste cria uma janela nominal de um segundo por taxa, com três fontes e execução sem esperas. Mede apenas as transições do modelo C++, sem eventos do Windows, desenho ou pausas de polling.

| Frequência nominal por fonte | Pacotes | Tempo total observado |
| --- | ---: | ---: |
| 125 Hz | 375 | 0,017 ms |
| 500 Hz | 1.500 | 0,067 ms |
| 1.000 Hz | 3.000 | 0,134 ms |
| 4.000 Hz | 12.000 | 0,544 ms |
| 8.000 Hz | 24.000 | 1,073 ms |

## Log em concorrência

O teste envia 240.000 eventos sintéticos em rajada, com leitura concorrente e pausa de 1 ms entre leituras. Os snapshots permaneceram ordenados. A rodada levou 37,06 ms, com p95 amostrado de 0,10 µs para inserir no log. A amostra está próxima da resolução de medição. O buffer de 16.384 sobrescreveu 207.232 eventos antes da leitura nessa rajada sem limitação de taxa. O teste mede a política de retenção e a consistência, sem representar polling físico de 8 kHz.

Em um teste Win32 de parada, a fila da thread de observação recebeu 5.150 mensagens de aplicativo sem entrada física. A sessão encerrou 5,13 ms após o pedido. Isso exercita despacho, cancelamento e limpeza com tráfego na fila. O teste não instala hook com supressão e não mede soltura sintética durante arraste.

## Processo Win32 em repouso

Executamos `MouseSplit-cli.exe --observe --seconds 12`, sem gravação de trace e sem eventos físicos no desktop isolado. Após 1 s de aquecimento, oito leituras por `Get-Process` espaçadas por aproximadamente 1 s registraram working set de **8,02–8,03 MiB** e memória privada de **1,35–1,36 MiB**. O processo acumulou **15,62 ms de CPU em 8,215 s** da janela de amostragem, cerca de **0,19% de um núcleo**. A granularidade do contador pesa nesta duração. A medição se refere ao motor em observação pela CLI. A GUI, o hook ativo, mouses físicos e o consumo durante arraste exigem medições distintas.

A CLI captura até 250.000 eventos de observação em memória, sem escrita em disco no caminho de entrada. Exporta após a sessão e sinaliza truncamento. Para reproduzir alta taxa com um mouse real, registre pacotes por coleção, falhas de leitura, lacunas no trace e throughput da aplicação alvo. O pico interno de overlay começa no processamento de um pacote que atualiza o cursor e termina na submissão da sobreposição. O pico de envio mede a chamada Win32 `SendInput`. Latência até apresentação ou entrega externa exige instrumentação adicional. [Captura e replay](replay.md), [método físico](sessao-assistida.md), [Microsoft sobre Raw Input em lotes](https://learn.microsoft.com/en-us/windows/win32/inputdev/using-raw-input)
