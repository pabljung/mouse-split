# Changelog

## 0.6.0 — aparência dos cursores e refinamento visual

- Editor por mouse com presets, prévia contextual, cor, escala, opacidade, contorno, estilo, rótulo, sombra, destaque de clique e restauração da aparência.
- Estados de conexão e configuração, feedback de operações e erros, e controles Qt refinados nos temas claro e escuro.
- Ícone original no aplicativo, bandeja e executável. Preferências antigas continuam legíveis.

## 0.5.0 — acesso por mouse e apresentação dos cursores

- Cada mouse pode usar uma tela, todas as telas ou uma seleção. Vários mouses podem usar a mesma tela.
- Apelido, cor e exibição do nome são gravados por dispositivo e perfil.
- O mouse que conduz o ponteiro do Windows mantém um marcador de cor. Os cursores virtuais usam a forma observada na posição correspondente quando ela está disponível.
- O agendamento dos overlays usa a taxa informada pelo monitor de destino. O diagnóstico registra submissões e latência interna separadamente dos eventos de entrada.

## 0.4.1 — posição e interação dos cursores

- As posições iniciais são calculadas a partir do ponteiro nativo em vez de começar no centro das telas quando a leitura do ponteiro está disponível.
- O modo Separar mouses move o ponteiro nativo com o último mouse elegível e usa cursores desenhados para os demais. O clique e a rolagem vão à posição do dispositivo correspondente.
- A tela inicial separa a prévia visual do teste interativo e indica associações que faltam.

## 0.4.0 — Qt Quick

- Interface Qt Quick com o mapa dos monitores como área principal, associação por arraste e navegação por teclado.
- Preferências e diagnósticos em áreas próprias, com temas claro, escuro e automático.
- Controlador C++ sem Qt para inventário, captura passiva e transferência da sessão.
- Build CMake e distribuição portátil com as bibliotecas dinâmicas do Qt.

## 0.3.2 — detecção automática

- A visão geral detecta entradas de mouse ao abrir e atualiza a lista ao conectar ou desconectar.
- Movimentos, cliques e rolagem destacam a origem sem iniciar uma sessão de teste.
- A visão geral reúne identificação, associação e prévia dos cursores. Os ensaios ativos ficam em Diagnóstico.

## 0.3.1 — interface

- Visão geral dedicada ao mapa, aos mouses e aos controles de entrada.
- Áreas de configurações e diagnóstico acessíveis pela navegação lateral.
- Controles, tabelas e mapa com cores próprias para os temas claro e escuro.

## 0.3.0 — mapa, perfis e replay

- Mapa interativo de monitores com associação por arraste ou seleção, perfis locais e preferências por mouse.
- Bandeja, controle de tema e inicialização opcional com o Windows.
- Modelo de movimento e arbitragem compartilhado entre execução Win32 e replay determinístico.
- Captura passiva por CLI, reprodução sem injeção, simulação de falhas e teste Win32 de dois controles.
- Verificação de parada sob tráfego e amostragem de atividade dos dois fluxos do hook em modos experimentais.
- Diagnóstico de latência interna do overlay e de envio, com estudo clean-room e veredito técnico da versão.

## 0.2.0 — diagnóstico

- Janela de inventário, identificação visual de telas, associação por mouse, observação, eventos recentes e restauração pelo teclado.
- Onze testes assistidos com veredito do operador, coordenadas, contadores e exportação CSV.
- Diagnóstico de sessão, window station, desktop da thread e desktop de entrada.
- Experimento de supressão isolado, com prazo de 10 segundos e sem reinjeção.
- Relatório de Multiplex e revisão dos limites de Raw Input e do hook.

## 0.1.0-poc

- Inventário Win32 de coleções de mouse e monitores.
- Modo de observação com cursores virtuais, associação por argumentos, limites espaciais e contadores locais.
- Experimento Switched com mapeamento completo, hook temporário, reinjeção marcada, arbitragem durante arrastes e desligamento por teclado.
- Testes do motor, teste de integração Win32 e procedimento para validação física e empacotamento x64.

O [registro de evidências](docs/testing/evidencias.md) identifica quais caminhos foram exercitados e quais continuam pendentes.
