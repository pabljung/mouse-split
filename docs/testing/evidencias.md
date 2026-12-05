# Registro de evidências

## 0.4.0 — interface Qt Quick

Na execução local com Windows 11 build 26200, Qt 6.12.1 e MSVC x64, as interfaces Qt e Win32 enumeraram três origens Raw Input e duas telas. Os seis testes do CTest cobriram motor, replay, APIs da plataforma, controlador, janela Win32 e janela Qt. O teste Qt enviou eventos à janela QML para associar um mouse por arraste, releu a associação e as preferências de um arquivo temporário e iniciou e encerrou uma sessão de observação pelo caminho normal da interface.

Foram capturadas as telas em temas claro e escuro, com janelas de 1040 × 744 e 780 × 600. O roteiro físico continua necessário para confirmar a correspondência entre os dois mouses e suas origens, desconexão e reconexão reais, DPI misto, movimentos simultâneos e entrega de cliques, rolagem e arraste a aplicações. O mecanismo de supressão e reinjeção segue experimental. [Validação física](sessao-assistida.md)

## 0.3.0 — mapa, perfis e replay

O build MSVC x64 exercita o modelo compartilhado, retenção concorrente, persistência, captura e replay por CLI, parada com tráfego na fila, dois controles Win32 e smoke da janela, incluindo seleção no mapa e edição de preferências em memória. A CLI gravou e reabriu o inventário inicial de uma sessão sem eventos físicos. O trace de teste independente exercitou amostras não vazias.

O host permanece em desktop isolado, com rejeição dos modos ativos. Os resultados para 0.3.0 estão no [veredito técnico](../versao-0.3.0.md), na [auditoria](../research/auditoria-0.3.md) e nas [medições](performance-0.3.md).

## 0.2.0 — diagnóstico

No Windows 11 build 26200, o aplicativo iniciou a janela e seus controles, enumerou quatro coleções Raw Input e duas telas e passou nos testes de atualização do inventário, associação, criação dos rótulos de tela, início e recuperação da observação e exportação CSV. A importação do CSV confirmou os eventos de início, encerramento e veredito de teste. Nesse ambiente, a observação não recebeu movimento físico.

O diagnóstico confirmou o processo na sessão 9 e em `WinSta0`, porém com a thread em um desktop isolado do Codex e a entrada em `Default`. `GetCursorPos` retornou 5. Supressão e Switched com mapeamento completo recusaram a ativação. Os testes de bancada não exercitaram bloqueio, clique, scroll, arraste ou recuperação com botões pressionados. [Causa do erro](../research/desktop-acesso.md), [roteiro físico](sessao-assistida.md)

O teste separado de `CreateSyntheticPointerDevice` aceitou toque e caneta e retornou erro 87 para mouse. Ele não injetou entrada. [Pesquisa sobre Multiplex](../research/multiplex.md)

## 0.1.0-poc

28 de novembro de 2026. Ambiente de execução Windows 11 build 26200, MSVC x64 14.50, desktop observado com duas telas de 1920 × 1080 lado a lado. O processo enumerou quatro coleções Raw Input. Sem movimentação física individual, não foi possível identificar quais coleções correspondem a mouses distintos. `GetCursorPos` retornou erro 5 na sessão de execução.

| Fase | Entrega e evidência | Limite ou próximo critério |
| --- | --- | --- |
| 1 — Pesquisa | Investigação das APIs Windows, documentação de projetos existentes e revisão independente. | As observações de outros autores permanecem atribuídas. Nenhum binário de referência foi executado. |
| 2 — Viabilidade | Comparação de quatro abordagens e ADR para um experimento sem driver. | A equivalência entre os fluxos do hook e Raw Input segue sem contrato documentado. |
| 3 — PoC | Inventário Win32 exercitado. Observação iniciou as sobreposições e encerrou pelo prazo, com zero pacotes e zero reinjeções. | O Switched recusou a ativação após verificar o desktop de entrada. Nenhuma supressão, injeção ou interação física foi observada. |
| 4 — Motor | Estado por coleção, limites, movimentação absoluta e relativa, arbitragem e encaminhamento experimental. Testes de lógica e smoke Win32 passaram. | A validação externa cobre dois mouses, cliques, rodas, arraste e restauração. A associação por argumentos exige reiniciar para mudar. |
| 5 — Desktop | A interface da PoC consiste na CLI, cursores e diagnóstico. | O painel, bandeja, temas, perfis e início com Windows dependem do portão de hardware. |
| 6 — QA | A integração detectou notificações de chegada de dispositivos já enumerados na inicialização. Após a correção, a observação iniciou e encerrou. Passaram os testes de geometria negativa e soltura de botões do roteador e a análise estática MSVC. | O procedimento T01–T10 permanece pendente. A revisão independente apontou risco residual de duplicação após remoção silenciosa do hook e falha de soltura sintética. |
| 7 — Desempenho | Medição local curta em repouso abaixo. | Faltam medições de latência física, movimento intenso, polling alto e longa duração. |
| 8 — Distribuição | Pipeline Windows e ZIP x64 portátil com hash, documentação e procedimento de pré-release. | O pipeline remoto ainda não foi executado. Instalador e release estável aguardam validação do produto. |

## Medição curta em repouso

`--observe --seconds 12` executou oculto, com as quatro sobreposições e sem pacotes Raw Input. Após 1 s de aquecimento, o PowerShell coletou oito amostras por `Get-Process` aproximadamente a cada segundo. A última leitura foi obtida em 8,117 s de janela amostrada.

| Métrica | Valor observado |
| --- | --- |
| Tempo de CPU adicional | 31,25 ms em 8,117 s, aproximadamente 0,39% de um núcleo nessa janela |
| Working set | 7,90 MiB nas oito amostras |
| Memória privada | 1,36 MiB nas oito amostras |
| Estado final | Código de saída 0 e contadores de captura e reinjeção em zero |

O resultado é uma amostra de repouso em desktop restrito. A precisão do contador de CPU é limitada para esta janela curta. A latência informada em zero na saída representa ausência de eventos medidos. [Protocolo de validação](validacao.md), [metodologia](../research/seguranca-performance.md)
