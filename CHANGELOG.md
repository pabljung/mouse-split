# Changelog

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
