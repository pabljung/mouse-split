# Como contribuir

Use o Visual Studio Build Tools com **Desktop development with C++**, ferramentas MSVC x64 e Windows SDK. Execute `build.cmd --test` para compilar e testar, e `build.cmd --analyze` para a análise estática. Veja o [guia de desenvolvimento](docs/desenvolvimento.md).

Inclua o build do Windows, modo, comportamento esperado e passos de reprodução quando relatar um problema. Em problemas de entrada, inclua evidência com dispositivos movidos separadamente e dados de foco/captura quando relevantes. Oculte caminhos de dispositivos, números de série e dados do desktop em registros públicos.

Nas contribuições ao motor, preserve o atalho de emergência, o limite da sessão experimental e o teste do desktop ativo. Novas afirmações de suporte precisam de evidência na [matriz](docs/compatibility/matriz.md). Para mudanças que afetam foco, arraste ou bloqueio de entrada, siga a [validação manual](docs/testing/validacao.md).

O desenvolvimento usa uma abordagem clean-room. Documente as fontes públicas e observações comportamentais que motivarem mudanças. Envie código e recursos sob termos compatíveis com a licença MIT.
