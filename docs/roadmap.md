# Roadmap

1. Executar testes físicos com duas telas, dois mouses e aplicativos de uso real. Medir ordem dos fluxos, supressão, clique, roda, foco e arraste. Validar Windows 10 e 11.
2. Confirmar se Switched satisfaz o cenário serializado e decidir quais falhas bloqueiam distribuição. Investigar filtro de dispositivo assinado se a supressão seletiva se tornar necessária e houver uma estratégia viável de manutenção.
3. Consolidar reconexão, associações dinâmicas, perfis e métricas de latência, CPU, memória, perda e duplicação em sessão prolongada.
4. Após validação do núcleo, implementar o painel desktop com arrastar e soltar, identificação visual, cores e nomes, estado dos dispositivos e diagnósticos. Adicionar temas, bandeja e início com Windows mediante configuração.
5. Verificar compatibilidade e recuperação antes de distribuir uma release estável. Decidir o formato do instalador com base nas dependências e na estratégia de assinatura.

Multiplex requer um experimento próprio com aplicações reais capazes de manter duas interações úteis simultâneas. O resultado do Switched não o aprova. [Arquitetura](architecture/arquitetura.md)
