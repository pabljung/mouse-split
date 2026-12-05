#pragma once

#include <array>

namespace ms {

struct DiagnosticStep {
    const wchar_t* title;
    const wchar_t* instructions;
};

inline constexpr std::array<DiagnosticStep, 11> diagnostic_steps{{
    {L"Identificar os dois mouses", L"Em Observar, mova A e pare. Mova B. Confira se linhas diferentes recebem os pacotes. Anote quais linhas pertencem aos dois mouses físicos."},
    {L"Isolar o movimento", L"Em Observar, mova apenas A e compare as duas posições. Repita com B. O outro cursor virtual deve permanecer parado."},
    {L"Associar os monitores", L"Use Identificar telas. Selecione cada mouse, escolha sua tela e clique em Associar. Inicie Observar e confira as associações."},
    {L"Ver os dois cursores", L"Em Observar, mova ambos até as quatro bordas das telas. Compare os cursores coloridos com as coordenadas da lista."},
    {L"Medir supressão isolada", L"Selecione Supressão e inicie pelo teclado. Mova cada mouse. Confira os overlays e se o cursor nativo permanece parado. Verifique se a entrada volta após o prazo."},
    {L"Testar cliques", L"Selecione Switched. Com uma janela comum em cada tela, faça um clique com cada mouse. Compare o gesto, os registros de envio e a única ação visível esperada em cada janela."},
    {L"Testar scroll", L"Em Switched, role sobre conteúdo com cada mouse separadamente. Compare a direção, a janela que rolou e a quantidade observável de ações."},
    {L"Testar arraste", L"Em Switched, selecione texto com A enquanto move B. Solte A e inverta. Confira o fim da seleção e anote qualquer ação concorrente descartada."},
    {L"Mover simultaneamente", L"Em Observar e em Switched, mova os dois ao mesmo tempo. Confira os retângulos e as posições. No Switched, registre também qualquer deslocamento nativo indesejado."},
    {L"Testar aplicativos reais", L"Em Switched, repita cliques, roda e arrastes em Explorer, navegador e Bloco de Notas. Registre qualquer duplicação, perda, alteração de foco ou alvo incorreto."},
    {L"Restaurar a entrada", L"Em sessões curtas, use Ctrl+Alt+F10, o botão Restaurar e o fim do prazo. Confira imediatamente movimento e clique nativos nos dois mouses."},
}};

}  // namespace ms
