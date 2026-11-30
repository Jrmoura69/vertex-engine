# Reações

Toda a lógica de "quando isto acontecer, faça aquilo" fica no próprio objeto, sem arquivo e sem programar. Ela aparece no Inspetor, na aba **Reações** (logo abaixo das Mecânicas).

```
Quando  Porta: Abriu
Fazer   1. Ligar "Luz da sala"
        2. Mostrar "A sala acendeu!"
```

## Criar

- **Sugestões** mostra reações prontas para o tipo do objeto:
  - **Porta:** som ao abrir, acender a luz mais perto, avisar quando está trancada.
  - **Coletável:** +1 moeda com aviso.
  - **Inimigo ou objeto com Vida:** pontos ao morrer, som ao levar dano.
  - **Área de gatilho:** abrir a porta mais perto, checkpoint, próxima fase.
  - **Luz:** alternar com a tecla F.
  - **Qualquer objeto:** aviso quando o jogador chega perto.
- **Nova reação** começa uma do zero. Depois é só escolher o **Quando** e somar passos em **Fazer…**.
- Clique numa reação para abrir ou fechar. Com o botão direito dá para **Duplicar**, **Desligar** ou **Apagar**.

## Quando…

| Gatilho | |
|---|---|
| Quando acontecer | um objeto avisa um evento das mecânicas dele (a lista vem das mecânicas: Porta → Abriu, Fechou, Trancou...) ou da Linha do Tempo (Terminou e os eventos das trilhas) |
| Ao tocar / Ao deixar de tocar | colisão ou gatilho deste objeto |
| Quando chegar perto | o jogador (ou outro objeto) chega a X metros; dispara de novo depois de se afastar |
| Ao apertar tecla | tecla apertada |
| Ao começar | quando o jogo começa |
| A cada N segundos | repete sozinho |
| Ao levar dano / Ao morrer | precisa de Vida no objeto |
| Ao clicar na UI | botão de uma tela .vui |

A opção **Só uma vez** faz a reação valer só na primeira vez.

## Fazer…

Tocar som, Mostrar aviso, Tocar linha do tempo, Mover/Girar/Escalar suave ([docs/MovimentoSuave.md](MovimentoSuave.md)), Ligar/desligar objeto, Alternar ligado, Mandar ação (as ações das mecânicas do alvo: Abrir, Trancar, Ligar...), Soltar partículas, Somar ao valor, Guardar valor, Mudar texto da UI, Mostrar/Esconder tela, Criar prefab, Destruir, Causar dano, Empurrar, Tocar animação, Definir posição, Carregar cena, Escrever no console e **Esperar** (pausa entre um passo e outro, sem travar o jogo).

Os passos rodam em ordem. A seta leva um passo para antes do anterior e a lixeira tira o passo.

## Por baixo

Cada reação é traduzida para um caminho de **script visual**: o gatilho vira um bloco de evento e cada passo vira um bloco de ação. Esse script roda pelo mesmo sistema dos scripts Lua, então funciona no Play, no jogo exportado, e muda na hora se você editar durante o Play.

**Abrir em blocos** salva as reações como `Assets/Scripts/<objeto>_Reacoes.vgraph` e abre o painel de blocos. Se o objeto não tinha script, o arquivo vira o script dele e as reações saem da aba (para não rodarem duas vezes).

Um script Lua também pode ouvir os eventos de qualquer objeto com `OnWorldEvent` (veja ScriptsLua.md).

## Código

- `Engine/Scenes/Reaction.h`: os dados.
- `Engine/Scripting/Reactions.h/.cpp`: tradução para blocos e Lua, descrições e sugestões (cenário 39).
- `Editor/EditorReactions.cpp`: a aba do Inspetor.
