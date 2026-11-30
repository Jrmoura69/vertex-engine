# Script Visual (blocos ligados por fios)

Lógica de jogo sem digitar código: blocos de **eventos**, **ações** e **valores** ligados por fios, num arquivo `.vgraph`. A Vertex traduz o gráfico para Lua e roda igual a um script `.lua`. Funciona no Play, no jogo exportado e com recarga ao salvar.

## Começar

1. No Navegador de Conteúdo: botão direito → **Criar → Script visual (blocos)**. Ele abre no painel **Script Visual** com um exemplo.
2. Ligue no objeto: arraste o `.vgraph` para a seção **Script** do Inspetor (ou para o objeto na cena).
3. Aperte Play.

## Usar o painel

- **Adicionar bloco:** clique na lista à esquerda (tem busca) ou use o botão direito no vazio.
- **Ligar:** arraste de um pino até outro. Soltar um fio no vazio abre o menu e liga no bloco novo.
- **Tirar fio:** Alt+clique no pino.
- **Vista:** roda do mouse = zoom; botão do meio (ou direito) arrastando = mover; **Centralizar** enquadra tudo.
- **Valores:** clique num bloco; à direita ficam os valores das entradas sem fio (número, sim/não, texto, vetor, tecla, cena, som, prefab, tela).
- A barra mostra **erros e avisos na hora** (o bloco com erro fica com borda vermelha). **Ver Lua** mostra o código gerado.

## Cores dos fios

| Cor | Tipo |
|---|---|
| branco | fluxo (a ordem das ações) |
| azul | objeto |
| verde | número |
| vermelho | sim/não |
| rosa | texto |
| amarelo | vetor |

Pino de objeto sem fio = **este objeto** (ou o nome escrito).

## Blocos

- **Eventos:** Ao começar, A cada frame, Ao apertar tecla, Ao tocar, Ao deixar de tocar, Ao clicar na UI, A cada N segundos, Ao levar dano, Ao morrer, **Quando acontecer** (um objeto avisa um evento das mecânicas: Porta abriu, Coletável coletado, Inimigo morreu...), **Quando chegar perto** (o jogador chega a X metros).
- **Fluxo:** Se (sim/não), Esperar (segundos, sem travar o jogo), Repetir, Só uma vez.
- **Ações:** Escrever no console, Mover/Girar (por segundo), Definir posição, Ligar/desligar objeto, Destruir, Criar prefab, Tocar som, Carregar cena, Mudar texto da UI, Mostrar/Esconder tela, Guardar valor, Somar ao valor, Causar dano, Mandar ação (aciona mecânicas: Abrir, Ligar...), Empurrar, Tocar animação, Tocar/Parar linha do tempo, Mover/Girar/Escalar suave (com curva e "esperar terminar"), Parar movimento, Alternar ligado, Mostrar aviso, Soltar partículas.
- **Valores:** Este objeto, Objeto pelo nome, Número, Texto, Sim/Não, Vetor, Ler valor (`Game.data`), Posição de, Nome de, Distância, Tecla segurada, Aleatório, Tempo de jogo, Existe.
- **Matemática e lógica:** Somar, Subtrair, Multiplicar, Dividir, Comparar, E, Ou, Não, Juntar texto.

Dica: para lógica curta ("quando a porta abrir, acender a luz"), a aba **Reações** do Inspetor é mais rápida; ela vira blocos com **Abrir em blocos** ([docs/Reacoes.md](Reacoes.md)).

## Exemplo: moeda

`Ao tocar` → `Se` (`Comparar`: `Nome de` *outro* `==` "Jogador") → sim → `Somar ao valor` "moedas" 1 → `Tocar som` → `Destruir objeto`.

Um texto de UI com `Moedas: {moedas}` mostra a contagem.

## Limites

- Um fluxo que volta para um bloco anterior é recusado (laço sem fim). Use **Repetir** ou **A cada N segundos**.
- Uma saída de fluxo segue para um lugar só. Para fazer duas coisas, ligue uma depois da outra.

## Código

`Engine/Scripting/VisualScript.h/.cpp` (catálogo de blocos, arquivo, tradução para Lua; cenário 36). O `ScriptSystem` traduz o `.vgraph` ao carregar. O painel fica em `Editor/EditorGraphEditor.cpp` e a área de blocos em `Editor/Framework/VxNodeCanvas.cpp`.
