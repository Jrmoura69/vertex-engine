# Linha do Tempo

Anima coisas no tempo, como um editor de vídeo: porta subindo, elevador, luz piscando, câmera de cutscene, som e eventos na hora certa.

Para abrir: **Janela → Linha do Tempo** (abre embaixo, ao lado do Navegador). Escolha um objeto e clique em **Criar linha do tempo**.

```
0s ──── 1s ──── 2s ──── 3s
Porta · Posição    ●──────────●
Luz · Ligado               ■ liga
Câmera: posição    ●────────────────●
Porta · Evento                      ◆ Fim da cutscene
```

## Como usar

- **Agulha (linha vermelha):** clique ou arraste na régua. A cena mostra aquela hora (prévia).
- **Tocar / Parar:** anima no próprio editor. **Parar** devolve a cena como era. A prévia também some sozinha ao apertar Play, ao salvar ou ao trocar de objeto.
- **Gravar:** leve a agulha até uma hora e mexa nos objetos na cena (mover, girar, escalar, ligar/desligar, cor, força e cor da luz). A Vertex cria os quadros-chave. Num objeto que ainda não estava animado, o valor de antes também vira um quadro na hora 0, para ele animar "de onde estava".
- **Ver pela câmera:** a vista do editor vira a câmera do jogo. Com **Gravar** ligado, voar com a vista grava a câmera. É assim que se faz uma cutscene.
- **Quadros:**
  - **Duplo clique** numa linha cria um quadro.
  - Arraste os losangos para mudar a hora. Eles grudam a cada 0,05 s e na agulha; segure Alt para soltar.
  - **Delete** apaga o quadro escolhido.
  - O **botão direito** abre as opções da trilha.
- **+ Trilha:** anima uma propriedade do objeto escolhido (Posição, Rotação, Escala, Ligado, Cor, Força/Cor da luz, Som, Evento) ou da câmera do jogo (posição, rotação, zoom).
- **Quadro escolhido:** hora, valor, **Até o próximo** (Linear, Suave, Pular, Começar/Terminar devagar, Passar e voltar, Mola, Quicar) e **Usar valor atual** / **Usar a vista do editor**.
- **Roda do mouse:** zoom. **Shift+roda:** andar na régua.

## Opções da linha do tempo

**Nome**, **Duração**, **Repetir** (volta ao começo), **Tocar ao começar** e **Velocidade**. Um objeto pode ter várias linhas do tempo (botão **Nova**).

## No jogo

- **Tocar ao começar**, uma **Reação** ("Fazer… → Tocar linha do tempo") ou o bloco **Tocar linha do tempo** (Script Visual) põem a linha para tocar.
- Trilhas de **Evento** avisam o nome escrito, e no fim ela avisa **Terminou**. Uma Reação "Quando acontecer → <objeto>: Terminou" continua a história.
- Trilhas de **Som** tocam o som na posição do alvo.
- A linha do tempo roda **depois** dos scripts. Por isso, numa cutscene ela manda na câmera mesmo com a câmera em terceira pessoa ligada; quando termina, a câmera volta a seguir o jogador.

Lua:

```lua
local cofre = Scene.Find("Cofre")
cofre:PlayTimeline("Abrir")        -- sem nome = a primeira
cofre:PauseTimeline("Abrir")
cofre:ResumeTimeline("Abrir")
cofre:StopTimeline("Abrir")
cofre:IsTimelinePlaying("Abrir")
cofre:GetTimelineTime("Abrir")
cofre:SetTimelineTime("Abrir", 1.5)   -- põe na hora (e aplica)
```

## Alvos

Cada trilha mexe no **dono** (alvo vazio), num **filho** dele pelo nome (o filho tem prioridade) ou em qualquer objeto da cena pelo nome. Por isso uma linha do tempo dentro de um prefab anima as peças daquele prefab.

## Código

- `Engine/Math/Easing.h/.cpp`: curvas.
- `Engine/Scenes/Timeline.h/.cpp`: dados, amostragem, aplicação e gatilhos.
- `Engine/Scripting/ScriptSystem.cpp`: reprodução, eventos e Lua.
- `Editor/Framework/VxTimelineCanvas.*`: a régua com as trilhas.
- `Editor/EditorTimeline.cpp`: o painel, a prévia e o Gravar.
- Testes: cenário 40 e autoteste do editor (gravar, prévia que volta, tocar no Play).
