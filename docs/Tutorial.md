# Vertex Engine — Tutorial: seu primeiro jogo

Em cerca de uma hora você monta, do zero, um jogo 3D de plataforma: o jogador anda e pula entre plataformas, coleta moedas, vê os pontos na tela e o jogo termina numa bandeira. No fim você exporta o jogo pronto para mandar a outras pessoas.

![O jogo de plataforma rodando no Play do editor](tutorial/05_play.png)

O que você vai aprender, nesta ordem:

1. Criar um projeto e conhecer o editor.
2. Montar a fase com objetos, materiais, luz e céu.
3. Ligar a física (colisores e corpos).
4. Escrever o primeiro script em Lua: o jogador.
5. Moedas, pontos, texto na tela e som.
6. Menu, pausa, opções, fim de jogo e save.
7. Testar e exportar.

**O que você precisa:** o Vertex Editor, instalado (Windows: *Menu Iniciar > Vertex Editor*; Linux: *Vertex Editor* no menu de aplicativos ou `vertex-editor` no terminal) ou compilado (pasta `bin/`, programa `Vertex_Editor`). Para os scripts, um editor de texto (o Bloco de Notas serve; o VS Code é melhor). Não precisa saber programar: os scripts deste tutorial são curtos e explicados linha a linha. Quem preferir não escrever código pode fazer a mesma lógica com **Reações** e **blocos** (veja "Sem programar" no fim).

**Este tutorial também está dentro do editor:** *Ajuda > Tutorial: seu primeiro jogo*, ou **Aprender** na tela de Projetos. Dá para seguir com o editor aberto ao lado.

**Convenções:** *Painel > Botão* indica onde clicar; teclas aparecem como `Ctrl+S`. Metros são a unidade do mundo: um cubo padrão tem 1 m de lado, e o eixo **Y** aponta para cima.

## Passo 1 — Abrir o editor e criar o projeto

Abra o `Vertex_Editor`. A primeira tela é a de **Projetos**: em cima ficam os projetos recentes (em cartões) e, embaixo, os modelos para começar um projeto novo.

| Modelo | O que vem pronto | Quando usar |
| --- | --- | --- |
| Vazio | Chão, cubo, câmera e sol | Para seguir este tutorial |
| Plataforma 3D | Menu, fase com moedas, inimigo, pausa, opções e fim de jogo | Para ver o resultado final deste tutorial |
| Carro e terreno | Terreno com morros, carro, portão, pêndulo e mola | Jogos de direção e física |
| Personagem | Boneco animado que anda, pula e sobe escada | Ação em terceira pessoa |
| Corrida realista | Pista de 1,5 km, 3 voltas contra 2 rivais com IA | Jogos de corrida |
| Mundo aberto | Terreno com 8 camadas pintadas, floresta, grama e lago | Cenários grandes |
| Física | Rampa, bolas e pilhas de caixotes | Brincar com corpos, colisores e juntas |
| Materiais e luz | Vitrine de metal, vidro, neon, luzes e céu | Aprender o visual |

![Tela de Projetos](tutorial/01_tela_inicial.png)

1. Clique no cartão **Vazio**.
2. Em **Nome**, digite `MeuJogo`.
3. Confira a pasta (ou clique em **Escolher...**). A linha "Será criado em" mostra o caminho final.
4. Clique em **Criar projeto**.

O editor cria esta pasta e já abre a cena inicial:

```
MeuJogo/
  Projeto.vproject    nome do jogo e cena inicial
  Assets/             Models/  Textures/  Sounds/  Scripts/ (scripts de exemplo)
  Scenes/main.vscene  a cena com chão, cubo, câmera e sol
  Prefabs/
```

Cada jogo fica numa pasta só dele, separada da engine. Para levar o projeto a outro PC, basta copiar a pasta. Da próxima vez, ele aparece em **Projetos recentes**; um clique abre.

## Passo 2 — Conhecer o editor

O editor tem cinco painéis, que dá para arrastar e encaixar onde quiser (*Janela > Restaurar arranjo padrão* volta ao início).

| Painel | Para que serve |
| --- | --- |
| **Cena** (centro) | A fase vista pela câmera do editor. Onde você seleciona e move objetos |
| **Hierarquia** (esquerda) | Lista de objetos da cena. Busca pelo nome, olho para esconder, arrastar um objeto para dentro de outro |
| **Inspetor** (direita) | Tudo do objeto selecionado. Sem seleção, mostra céu, sol, sombras e névoa da cena |
| **Assets** (embaixo) | Os arquivos do projeto, em miniaturas ou lista, com busca no projeto inteiro |
| **Console** (embaixo) | Mensagens da engine: informações, avisos em amarelo, erros em vermelho |

![O editor com um projeto novo](tutorial/02_editor.png)

Na base da janela, a **barra de status** mostra a cena aberta (com `*` quando falta salvar), a última mensagem, avisos e erros (clique para abrir o Console) e o FPS.

**Mexer a câmera do editor** (com o mouse sobre a Cena):

| Ação | Como |
| --- | --- |
| Olhar e voar | Botão direito segurado + mouse; W A S D anda, Q E desce e sobe, Shift acelera |
| Arrastar a vista | Botão do meio |
| Girar em volta do objeto | Alt + botão esquerdo |
| Aproximar | Rodinha |
| Focar no selecionado | F |

**Atalhos que você vai usar o tempo todo:** W / E / R mover, girar e escalar · Ctrl+D duplicar · Delete apagar · F2 renomear · Ctrl+Z / Ctrl+Y desfazer e refazer · Ctrl+S salvar · Ctrl+P Play · Ctrl+, preferências.

**Preferências** (*Editar > Preferências...*): tamanho da interface (bom para telas grandes), tema escuro ou claro e cor de destaque. Ficam salvas para as próximas vezes.

## Passo 3 — Montar a fase

A fase vai ter um chão inicial, três plataformas em escada e uma bandeira no fim. Tudo é feito com cubos.

**Criar e posicionar as plataformas**

1. Selecione o **Cubo** que veio na cena e aperte **F2** para renomear: `Plataforma1`.
2. No Inspetor, em **Transform**, digite **Escala** `4  0.5  4` (largura, altura, profundidade em metros) e **Posição** `0  1  6`. Os campos têm faixas vermelha, verde e azul: X, Y e Z. Também dá para arrastar o número com o mouse.
3. Aperte **Ctrl+D** duas vezes para duplicar. Mude a posição das cópias para `4  2  12` e `-2  3  18` e renomeie para `Plataforma2` e `Plataforma3`.
4. Para mover com o mouse, aperte **W** e arraste as setas coloridas na Cena. Com **Encaixe** ligado (ímã na barra da Cena, ou Ctrl segurado) o objeto anda de 0,5 em 0,5 m.

**Cores e materiais**

Selecione uma plataforma e, em **Material**, clique no quadrado de **Cor**. *Metálico* e *Rugosidade* mudam o brilho: metálico 1 e rugosidade 0,2 parece metal polido. Para usar uma imagem, arraste um PNG do painel Assets até o objeto na Cena ou até o campo **Textura**.

**A bandeira**

*+ Criar > Cubo*, escala `0.2  2  0.2`, posição em cima da última plataforma (`-2  4.5  18`), cor amarela, nome `Bandeira`.

**Luz, céu e sombras**

Clique num espaço vazio da Hierarquia para tirar a seleção. O Inspetor mostra a cena:

- **Sol**: direção, cor e intensidade. Um sol mais baixo deixa sombras compridas.
- **Céu**: *Gradiente* desenha um céu com o disco do sol; também aceita uma foto 360.
- **Sombras**: *Seguir a câmera (em cascata)* mantém sombras nítidas em fases grandes.
- **Névoa** e **Pós-processamento**: profundidade, brilho (bloom) e cor da imagem.

Para uma lâmpada ou tocha: *+ Criar > Luz pontual*. Na Cena, cada luz aparece como um ícone redondo; clique no ícone para selecionar.

Salve com **Ctrl+S**.

O editor também guarda uma **cópia automática** da cena a cada 3 minutos (em *Editar > Preferências* dá para mudar). Se o computador desligar ou o editor fechar sem querer, ao abrir o projeto de novo aparece **Recuperar trabalho não salvo**. A cópia nunca troca o arquivo da cena: só o Ctrl+S faz isso.

## Passo 4 — Física: colisores e corpos

Um objeto só é sólido se tiver **colisor** (a forma que bate) e só cai ou é empurrado se tiver **corpo** do tipo Dynamic.

| Tipo de corpo | Comportamento | Exemplo |
| --- | --- | --- |
| Static (parado) | Nunca se mexe; os outros batem nele | Chão, paredes, plataformas |
| Dynamic (física move) | Cai, quica, é empurrado | Caixas, bolas, o jogador deste tutorial |
| Kinematic (código move) | Só o script move, mas empurra os outros | Elevador, plataforma que vai e volta |
| Character (personagem) | Controlador pronto: sobe degraus e rampas | Personagem animado |

**Deixar as plataformas paradas.** O cubo que veio na cena era Dynamic. Selecione cada plataforma e, em **Corpo físico > Tipo**, escolha **Static (parado)**. Se algum objeto não tiver colisor, use **Colisor > + Caixa** e depois **Ajustar à malha**.

**Criar o jogador.**

1. *+ Criar > Cubo*, nome `Jogador`, posição `0  1  0`, escala `0.8  0.8  0.8`, cor azul.
2. Em **Corpo físico**: tipo **Dynamic**, massa `1`, e marque **Travar rotação (personagens)** para ele não tombar, e ponha Atrito em 0 para ele não grudar nas paredes.

**Testar.** Aperte **Ctrl+P** (ou o botão verde **Play** no alto). A cena ganha uma moldura azul e o jogo roda dentro do editor: o jogador cai e para no chão. Aperte **Ctrl+P** de novo para parar. Tudo volta a ser como era antes do Play, então pode testar valores à vontade.

Dica: no Play, **Ctrl+Shift+P** pausa e **Ctrl+Alt+P** avança um quadro, ótimo para ver uma colisão de perto.

## Passo 5 — O jogador: primeiro script em Lua

Scripts dizem o que um objeto faz. Cada script é um arquivo `.lua` com uma tabela, as variáveis em `props` (aparecem no Inspetor) e funções que a engine chama: `Start` uma vez no começo e `Update(dt)` a cada quadro, sendo `dt` o tempo do quadro em segundos.

1. Selecione o **Jogador** e, no Inspetor, em **Script (Lua)**, clique em **+ Novo script**. Dê o nome `MeuJogador`.
2. Clique em **Editar o código**. O arquivo abre no editor de texto do sistema.
3. Troque todo o conteúdo por este e salve:

```lua
-- MeuJogador.lua: anda com WASD (ou analógico) e pula com Espaço (ou A).
local Jogador = {
    props = {
        velocidade = 6.0,   -- metros por segundo
        pulo = 7.0,         -- força do pulo
    },
}

function Jogador:Start()
    self.inicio = self.object.position   -- guarda onde começou
end

function Jogador:Update(dt)
    local o = self.object

    -- Direção em relação à câmera, só no plano do chão.
    local frente = Scene.camera.forward:Flat():Normalized()
    local direita = Scene.camera.right:Flat():Normalized()
    local mover = direita * Input.GetAxis("Horizontal") + frente * Input.GetAxis("Vertical")

    -- Muda só a velocidade de lado; a de cima/baixo é da gravidade.
    o.velocity = Vec3(mover.x * self.velocidade, o.velocity.y, mover.z * self.velocidade)

    -- Pula só se estiver no chão.
    if o.grounded and (Input.WasKeyPressed("Space") or Input.WasButtonPressed("A")) then
        o.velocity = Vec3(o.velocity.x, self.pulo, o.velocity.z)
    end

    -- Caiu no vazio: volta ao início.
    if o.worldPosition.y < -10 then
        o.position = self.inicio
        o.velocity = Vec3.zero
    end
end

return Jogador
```

Ao salvar, o editor recarrega o script na hora (até durante o Play). As variáveis **velocidade** e **pulo** aparecem no Inspetor, e cada objeto pode ter valores diferentes. Se houver um erro, ele aparece no Console com o arquivo e a linha, sem fechar nada.

![Objeto com script no Inspetor](tutorial/04_script_inspetor.png)

**A câmera segue o jogador.** *+ Criar > Objeto vazio*, nome `Camera`. Arraste `Assets/Scripts/CameraTerceiraPessoa.lua` do painel Assets até esse objeto. Em **alvo**, deixe `Jogador`; **distancia** e **alturaOlhar** ajustam o enquadramento.

Aperte **Ctrl+P** e jogue: clique na Cena para ela receber o teclado, ande com WASD e pule de plataforma em plataforma. **Esc** devolve o teclado ao editor.

## Passo 6 — Moedas, pontos e texto na tela

A moeda usa um **gatilho**: um colisor que detecta quem entra, mas não bloqueia. O projeto já veio com o script `Moeda.lua`, que gira a moeda, soma pontos em `Game.data.moedas`, toca um som e some quando o jogador encosta.

**Criar uma moeda**

1. *+ Criar > Cilindro*, nome `Moeda`, escala `0.6  0.08  0.6`, rotação `90  0  0` (de pé), cor dourada com **Metálico** 1.
2. Em **Colisor**, marque **Gatilho (detecta, não bloqueia)**. O corpo pode ficar Static.
3. Arraste `Assets/Scripts/Moeda.lua` até o objeto. No Inspetor, **quemPega** já diz `Jogador` (o nome do seu jogador) e **valor** diz quantos pontos vale.

**Transformar em prefab** (modelo reutilizável). Com a moeda selecionada, clique em **Salvar como prefab** no fim do Inspetor. Ela vira `Prefabs/Moeda.vprefab`. Agora arraste esse arquivo do painel Assets para a Cena quantas vezes quiser: cada cópia já vem com colisor, gatilho e script. Espalhe umas 6 moedas pelas plataformas.

**Mostrar os pontos.** Abra `MeuJogador.lua` e acrescente estas linhas no fim da função `Update`, antes do último `end` dela:

```lua
    -- Placar: retângulo escuro e texto (em pixels, a partir do canto de cima).
    UI.Rect(16, 14, 220, 44, Vec3(0, 0, 0), 0.45)
    UI.Text("Moedas: " .. (Game.data.moedas or 0), 28, 22, 26, Vec3(1, 0.88, 0.3))
```

`UI.Text(texto, x, y, tamanho, cor)` escreve na tela; `Vec3(r, g, b)` é uma cor de 0 a 1. `Game.data` é uma tabela que continua existindo quando o jogo troca de cena, por isso guarda os pontos.

![O placar na tela durante o Play](tutorial/07_placar.png)

**O fim da fase.** Arraste `Assets/Scripts/Chegada.lua` para a **Bandeira** e marque o colisor dela como **Gatilho**. Quando o jogador chega, aparece "Você venceu!" com as moedas, o recorde é guardado e o jogo vai para a cena em **proximaCena**.

## Passo 7 — Som e música

A Vertex toca **WAV, MP3, FLAC e OGG**. Para importar um som, arraste o arquivo do seu computador para a janela do editor: ele é copiado para a pasta aberta no painel Assets (abra `Assets/Sounds` antes).

Nos scripts:

| Comando | O que faz |
| --- | --- |
| `Audio.Play("Assets/Sounds/coin.wav", 0.8)` | Toca um efeito (volume de 0 a 1) |
| `Audio.PlayAt("...", posicao, volume, tom)` | Efeito em 3D: mais baixo longe da câmera |
| `Audio.PlayMusic("Assets/Sounds/music.ogg", 0.4)` | Música de fundo, repetindo |
| `Audio.StopMusic()` | Para a música |
| `Audio.SetMusicVolume(v)` e `Audio.SetEffectsVolume(v)` | Volumes separados (a tela de opções usa) |

**Som no pulo.** Em `MeuJogador.lua`, dentro do `if` do pulo, logo depois da linha que muda `o.velocity`, acrescente:

```lua
        Audio.Play("Assets/Sounds/throw.wav", 0.35, 1.7)   -- o 3º número muda o tom
```

**Música.** No `Start` do jogador, acrescente `Audio.PlayMusic("Assets/Sounds/music.ogg", 0.3)`. Os sons `coin.wav`, `throw.wav`, `bounce.wav` e `music.ogg` vêm com a engine: o jogo exportado os leva junto automaticamente, mesmo que não estejam na pasta do projeto.

Dica: OGG é o melhor formato para música. A mesma música tem 17 KB em OGG e 350 KB em WAV.

## Passo 8 — Menu, pausa, opções, fim de jogo e save

O projeto já tem estas telas prontas. Cada uma é um script que você liga num **objeto vazio** (*+ Criar > Objeto vazio*). Todas funcionam com mouse, teclado (setas + Enter) e controle (direcional + A).

| Script | Nome do objeto | Em qual cena | O que faz |
| --- | --- | --- | --- |
| `Menu.lua` | qualquer | Uma cena só para o menu | Jogar, Continuar (se houver save), Opções, Sair |
| `Pausa.lua` | qualquer | A fase | Esc, P ou Start pausa: Continuar, Opções, Menu, Sair |
| `Opcoes.lua` | `Opcoes` | Na fase e no menu | Volume da música e dos efeitos, tela cheia (ficam salvos) |
| `GameOver.lua` | `GameOver` | A fase | Fim de jogo com recorde: Tentar de novo ou Menu |

**Criar o menu**

1. *Arquivo > Nova cena* (Ctrl+N) e salve como `Scenes/menu.vscene`.
2. Crie um objeto vazio `Menu` e arraste `Menu.lua` para ele. No Inspetor, mude **titulo** para o nome do seu jogo e **cenaDoJogo** para `Scenes/main.vscene` (a sua fase).
3. Crie outro objeto vazio chamado exatamente `Opcoes` e ligue `Opcoes.lua`.
4. Com a cena do menu aberta, use *Arquivo > Usar como cena inicial do jogo*. Agora o jogo começa no menu.

**Pausa e fim de jogo na fase.** Abra `Scenes/main.vscene` de novo e crie três objetos vazios: um com `Pausa.lua`, um chamado `Opcoes` com `Opcoes.lua` e um chamado `GameOver` com `GameOver.lua`. Em `GameOver`, ajuste **cenaDoJogo** e **menu** para as suas cenas. No editor, teste a pausa com **P** (o Esc devolve o teclado ao editor).

Para chamar o fim de jogo do seu script (por exemplo, ao perder todas as vidas): `Scene.Find("GameOver").script:Mostrar(Game.data.moedas)`.

**Salvar o progresso.** A API `Save` grava arquivos no computador do jogador:

```lua
-- Guardar (por exemplo, ao pegar uma moeda):
Save.Set("cena", "Scenes/main.vscene")      -- o "Continuar" do menu abre esta cena
Save.Set("moedas", Game.data.moedas)
Save.Set("posicao", self.object.position)
Save.Write("auto")

-- Continuar (no Start do jogador). O menu já leu o save e marcou continuar:
if Game.data.continuar then
    Game.data.continuar = nil
    Game.data.moedas = Save.Get("moedas", 0)
    self.object.position = Save.Get("posicao", self.inicio)
end
```

O menu mostra **Continuar** quando existe o save `auto`. Guarda números, textos, `true`/`false`, posições (`Vec3`) e tabelas. No jogo exportado os saves ficam na pasta de dados do usuário; testando no editor, na pasta `Saves` do projeto.

## Passo 9 — Testar no jogo e exportar

**Testar como o jogador vê.** O Play roda dentro do editor. Para ver o jogo de verdade, numa janela separada e com a cena como está (sem precisar salvar), aperte **F5** ou clique em **Testar no jogo**, na barra da Cena.

**Configurar o jogo.** *Arquivo > Configurações do jogo...*:

- Nome e versão do jogo.
- Cena inicial (o menu).
- Tamanho da janela, tela cheia e VSync.
- Ícone: arraste um PNG do painel Assets.
- Imagem da tela de carregamento (opcional). Toda troca de cena mostra "Carregando..." com uma barra enquanto os arquivos são lidos.

**Exportar.** *Arquivo > Exportar jogo...* (Ctrl+B), escolha a pasta (o padrão é `Build/<NomeDoJogo>` dentro do projeto) e clique em **Exportar**. Marque **Juntar os arquivos num só (Data.vpak)** para entregar uma pasta mais limpa.

Sai uma pasta pronta para mandar a outras pessoas. Ela roda sem instalar nada e leva só o que o jogo usa: as cenas, os scripts, os modelos, as imagens e os sons citados, mais os arquivos da engine. O exportador também gera um script do Inno Setup (`.iss`) para quem quiser criar um instalador no Windows.

Depois de exportar, a janela mostra o resultado: quantos arquivos foram, o tamanho e um aviso se algum arquivo citado não foi encontrado.

## Sem programar

Quase tudo que os scripts deste tutorial fazem também dá para montar sem código:

- **Reações** (aba no Inspetor): "Quando outro objeto encosta → Somar ao valor (moedas) → Tocar som → Destruir objeto". Veja o guia *Reações*.
- **Mecânicas prontas** (*Adicionar mecânica* no Inspetor): Coletável, Porta (com chave), Inimigo, Área de gatilho, ligadas por conexões. Veja *Mecânicas prontas*.
- **Smart Setup**: arraste um boneco `.glb` para a cena e escolha *Personagem Jogável*. Ele já anda com WASD, pula e a câmera segue. Veja *Smart Setup*.
- **Telas de UI** (`.vui`): o placar e o menu feitos arrastando textos e botões. Veja *Telas de UI*.
- **Blocos** (`.vgraph`): quando a lógica cresce, *Abrir em blocos* transforma as Reações num script visual.

## Tutoriais rápidos com os modelos

Crie um projeto com cada modelo e explore. Cada um mostra uma parte da engine:

| Modelo | Abra e olhe | Experimente |
| --- | --- | --- |
| Plataforma 3D | `menu.vscene` e `plataforma.vscene`; os scripts em `Assets/Scripts` | Mudar **velocidade** e **pulo** do jogador no Inspetor e dar Play |
| Carro e terreno | O carro (seção *Veículo*) e o terreno | Pintar o terreno com o pincel e dirigir por cima |
| Personagem | O boneco (corpo *Character*, aba *Movimento*) | Trocar as animações e ver a mistura andar/correr |
| Corrida realista | A rota dos rivais e a pista | Mudar o número de voltas e a velocidade da IA |
| Mundo aberto | *Folhagem* e *Encher com água* no terreno | Pintar mais árvores e subir o lago |
| Física | Os caixotes (corpo *Dynamic*, massa, atrito) | Dar Play e jogar uma bola na pilha; criar uma *Junta* |
| Materiais e luz | Materiais com *Relevo, brilho e transparência*; céu e névoa | Mudar a hora do dia e ver as sombras andarem |

## Próximos passos

| Quer fazer | Onde começar |
| --- | --- |
| Personagem animado (andar, correr, pular) | Arraste um `.glb` com esqueleto para a Cena; corpo **Character**; script `JogadorAnimado.lua`; cena `personagem.vscene` |
| Cenário com morros, estradas e chão pintado | *+ Criar > Terreno*: vem plano e com a barra de pincéis na cena (subir, descer, suavizar, nivelar, rampa, ruído, terraços, erosão, buraco, pintar, folhagem). `[` `]` mudam o tamanho, Esc sai. Até 8 texturas com relevo |
| Grama, árvores, pedras e lago | No inspetor do terreno: *Folhagem > + Folhagem* e o pincel **Folhagem** (`-`), ou *Preencher*; *Encher com água* faz o lago. Veja a cena `natureza.vscene` |
| Carro para dirigir | *+ Criar > Carro (veículo)* e o script `DirigirCarro.lua`; cena `mundo.vscene` |
| Portas, correntes, molas | Seção **Junta** do Inspetor (dobradiça, corda, mola, trilho, com motor) |
| Fogo, fumaça, chuva, magia | *+ Criar > Efeito de partículas* |
| Inimigo que persegue | Script `InimigoPersegue.lua` |
| Visual caprichado | Sem nada selecionado: Céu, Névoa, Pós-processamento; no material, *Relevo, brilho e transparência* |

**Onde consultar:** *Ajuda > Guias e tutoriais* (ou **Aprender** na tela de Projetos) tem todos os guias dentro do editor, como [Scripts Lua](ScriptsLua.md) (todos os comandos de script, com exemplos), [Reações](Reacoes.md) e [Arquivos e recuperação](Arquivos.md). O `README.md` resume o editor, a física e a exportação. Os scripts em `Assets/Scripts` são curtos e comentados: abrir um deles é a forma mais rápida de aprender.

**Problemas comuns**

| Problema | Solução |
| --- | --- |
| O jogador atravessa o chão | O chão precisa de colisor e corpo Static; confira o colisor com *Ajustar à malha* |
| O jogador tomba ou rola | Marque **Travar rotação** no corpo físico |
| O teclado não mexe o jogo no Play | Clique na Cena para ela receber o teclado (o Esc solta) |
| A moeda não some | O colisor dela precisa estar marcado como **Gatilho**, e **quemPega** precisa ter o nome exato do jogador |
| O script não faz nada | Veja o Console: erros de Lua aparecem com arquivo e linha. O arquivo precisa terminar com `return` e o nome da tabela |
| Ficou tudo pequeno na tela | *Editar > Preferências* > Tamanho da interface |
| O editor fechou sozinho | Abra o projeto de novo e clique em **Recuperar** na janela que aparece |
| "Arquivo de uma versão mais nova" no Console | O arquivo foi salvo por uma Vertex mais nova. Ele abre, mas atualize a engine para não perder nada ([Arquivos e recuperação](Arquivos.md)) |
