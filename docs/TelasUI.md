# Telas de UI e Editor de UI

Menus e HUD (pontos, vida, botões) feitos arrastando elementos, sem programar. Cada tela é um arquivo `.vui`.

## Criar e editar

1. No Navegador de Conteúdo: botão direito → **Criar → Tela de UI (menu ou HUD)**. Ela abre no **Editor de UI**, já com um exemplo (pontos e barra de vida).
2. Use a barra para adicionar **Texto**, **Botão**, **Imagem**, **Painel** e **Barra**.
3. Na prévia (desenhada igual ao jogo): arraste para mover. O quadradinho no canto muda o tamanho. Shift desliga o encaixe de 4 px.
4. Ctrl+S salva. Ctrl+Z, Ctrl+Y, Ctrl+D e Delete agem na tela quando o painel está em foco.
5. Arraste o `.vui` para a cena: vira um objeto com o componente **Tela de UI**. A tela aparece no Play enquanto o objeto estiver ligado.

O seletor de tamanho (1280×720, 1920×1080, 4:3, celular em pé) mostra como a tela fica em outras resoluções.

## Âncoras

Cada elemento fica preso a um ponto da tela (cantos, meios ou centro), mostrado na prévia como um **ponto amarelo**. X e Y dizem quanto o elemento sai desse ponto. Assim o placar fica no canto de cima e o botão no centro em qualquer resolução. A tela inteira é escalada pelo menor lado da tela de referência (1280×720).

Trocar a âncora no Inspetor não tira o elemento do lugar.

## Valores do jogo nos textos

| Texto | Mostra |
|---|---|
| `Pontos: {pontos}` | `Game.data.pontos` |
| `Vida: {Jogador.vida}` | a vida (componente Vida) do objeto "Jogador" |
| `{Carro.combustivel}` | a propriedade (ou variável de script) do objeto |

A **barra** usa o campo **Valor** com a mesma regra (ex.: `Jogador.vida` usa a vida máxima como cheia; nos outros casos vale o campo **Máximo**).

## Botões sem programar

| Ação | Faz |
|---|---|
| Carregar cena | troca de fase |
| Abrir outra tela | mostra outra `.vui` (cria o objeto se não existir) |
| Fechar esta tela | desliga o objeto da tela |
| Sair do jogo | fecha o jogo |
| Avisar o Lua | só avisa: `UI.Clicked("nome")` fica verdadeiro no frame seguinte |

Botões funcionam com mouse, teclado e controle (mesma navegação do `UI.Button`).

## Lua

```lua
if UI.Clicked("Jogar") then ... end      -- qualquer botão (todas as ações avisam)
UI.SetText("Pontos", "Recorde!")          -- troca o texto de um elemento (UI.ClearText volta)
UI.Show("Telas/pausa.vui")                -- mostra / UI.Hide esconde / UI.IsShown pergunta
```

## Código

`Engine/UI/UILayout.h/.cpp` (formato, âncoras, desenho; cenário 34). O jogo desenha as telas no `ScriptSystem`. O editor fica em `Editor/EditorUIEditor.cpp`. O jogo exportado leva os `.vui` e o que eles citam (imagens, cenas, outras telas).
