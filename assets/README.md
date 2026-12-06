# Ícones do MouseSplit

`app-icon.svg` é a fonte vetorial do ícone do aplicativo. `MouseSplit.ico` contém
as versões 16, 24, 32, 48, 64, 128 e 256 px usadas pelo Windows. A janela Qt
usa `app-icon.png`, produzido pelo mesmo gerador. Os símbolos em
`icons/` seguem grade 24 × 24, traço 1,8 px e extremidades arredondadas.

Todos os desenhos são originais do projeto e cobertos pela licença MIT do
repositório. Não há biblioteca de ícones externa nem atribuição adicional.

Para regenerar os arquivos derivados após editar o SVG principal:

```powershell
python -m pip install PySide6 Pillow
python assets/generate_icons.py
```

Esses pacotes só são necessários para regenerar os recursos, não para executar
o MouseSplit. O gerador também reescreve os SVGs menores a partir dos caminhos
vetoriais definidos nele.
