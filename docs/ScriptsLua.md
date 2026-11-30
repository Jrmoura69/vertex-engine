# Scripts Lua da Vertex Engine

A lógica de cada jogo é escrita em **Lua 5.4**, sem recompilar a engine (o equivalente aos scripts C# da Unity). O Visual Studio só é necessário para mexer no próprio motor.

## Começando

1. No editor, selecione um objeto. No **Inspetor**, seção **Script (Lua)**, digite um nome e clique em **+ Novo script** (ou arraste um `.lua` do painel Assets para o objeto).
2. Clique em **Editar o código**: o arquivo abre no editor de texto do sistema (Bloco de Notas, VS Code...).
3. Salve o arquivo. O editor recarrega sozinho, até durante o Play.
4. Aperte **▶ Play** (Ctrl+P).

Cada objeto tem **um** script. O arquivo devolve uma tabela com as funções do objeto:

```lua
local Moeda = {
    -- Variáveis que aparecem no Inspetor (número, true/false, texto ou Vec3).
    props = {
        giro = 120,
        som = "Assets/Sounds/coin.wav",
    },
}

function Moeda:Start()                -- uma vez, quando o jogo começa (ou o objeto aparece)
end

function Moeda:Update(dt)             -- todo frame; dt = segundos desde o frame anterior
    self.object:Rotate(Vec3(0, self.giro * dt, 0))
end

function Moeda:OnCollisionEnter(outro) -- outro objeto encostou (ou entrou, se for gatilho)
    if outro.name == "Jogador" then
        Audio.Play(self.som)
        self.object:Destroy()
    end
end

function Moeda:OnCollisionExit(outro)  -- o contato terminou
end

function Moeda:OnReload()              -- (opcional) o arquivo foi salvo e recarregado
end

return Moeda                           -- obrigatório
```

- `self` é a instância do script naquele objeto. Cada objeto com o mesmo script tem a sua.
- `self.object` é o objeto (veja **GameObject** abaixo).
- Cada variável de `props` vira `self.nome`, com o valor do Inspetor (ou o padrão escrito no script). Mudar o valor no Inspetor durante o Play chega ao script na hora.
- Variáveis criadas no código (`self.vidas = 3`) são só do script. Elas não aparecem no Inspetor nem vão para o arquivo da cena.
- Ao recarregar, as instâncias **continuam com os valores atuais**; só o código muda.

### Erros

Um erro não derruba o jogo nem o editor. A mensagem vai para o **Console**, em vermelho, com o arquivo e a linha:

```
Erro no script: Assets/Scripts/Moeda.lua:12: attempt to index a nil value (local 'alvo')  [em Update de 'Moeda'; desligado ate salvar o script]
```

A função que falhou fica desligada naquele objeto até você salvar o arquivo de novo. Use `Log(...)` (ou `print`) para mostrar valores no Console.

## Referência

Convenções:
- **Posições** em metros. **Rotações** em graus, no formato `Vec3(x, y, z)`. **Cores** em `Vec3(r, g, b)`, de 0 a 1.
- A **frente** de um objeto é o eixo **+Z** (a seta azul do gizmo).
- Caminhos de arquivo são relativos à pasta do projeto (`"Assets/Sounds/coin.wav"`).

### Vec3

| | |
|---|---|
| `Vec3(x, y, z)`, `Vec3()` | cria (`Vec3()` = 0, 0, 0) |
| `v.x`, `v.y`, `v.z` | componentes |
| `a + b`, `a - b`, `-a` | soma, subtração, inverso |
| `v * 2`, `2 * v`, `v / 2`, `a * b` | escala; `a * b` multiplica componente por componente |
| `v:Length()`, `v:LengthSquared()` | tamanho |
| `v:Normalized()` | mesmo sentido, tamanho 1 |
| `a:Dot(b)`, `a:Cross(b)` | produto escalar / vetorial |
| `a:Distance(b)` | distância entre dois pontos |
| `a:Lerp(b, t)` | mistura (t = 0 → a, t = 1 → b) |
| `v:Flat()` | o mesmo vetor com y = 0 (direção no chão) |
| `Vec3.zero`, `Vec3.one`, `Vec3.up`, `Vec3.right`, `Vec3.forward` | constantes |

Atenção: `obj.position` devolve uma **cópia**. `obj.position.x = 5` não muda nada; use `obj.position = Vec3(5, p.y, p.z)`.

### GameObject (`self.object`, `Scene.Find(...)`, `outro`)

| Campo / função | |
|---|---|
| `name` | nome (ler e mudar) |
| `active` | ativo (false = some e para de rodar) |
| `position`, `rotation`, `scale` | transform local (rotação em graus) |
| `worldPosition` | posição no mundo (só leitura) |
| `forward`, `right`, `up` | direções do objeto no mundo (frente = +Z) |
| `Translate(v)` | anda `v` metros |
| `Rotate(graus)` | gira, ex.: `Rotate(Vec3(0, 90 * dt, 0))` |
| `LookAt(ponto)` | vira a frente (+Z) para o ponto |
| `velocity`, `angularVelocity` | velocidade do corpo físico |
| `AddImpulse(v)` | empurrão (pulo, explosão); considera a massa |
| `grounded` | está apoiado em algo (para pular) |
| `mass` | massa em kg |
| `bodyType` | `"static"`, `"dynamic"`, `"kinematic"` ou `"character"` |
| `stepHeight`, `maxSlope` | Character: degrau mais alto (m) e rampa mais inclinada (graus) que ele sobe |
| `HasLight()`, `lightEnabled`, `lightColor`, `lightIntensity`, `lightRange` | luz do objeto (acender/apagar, cor, força, alcance) |
| `lightShadows` | a luz faz sombra (true/false) |
| `emission`, `emissionStrength` | brilho próprio do material (cor `Vec3` e força; acima de 1 brilha com o bloom) |
| `opacity` | 0 = invisível, 1 = sólido (abaixo de 1 o material vira translúcido sozinho) |
| `HasParticles()` | tem emissor de partículas |
| `SetParticles(nome)` | coloca partículas prontas: `"fogo"`, `"fumaca"`, `"faiscas"`, `"chuva"`, `"explosao"`, `"magia"` |
| `PlayParticles()`, `StopParticles(apagar)` | começa / para de soltar (`apagar = true` some com as que existem) |
| `EmitParticles(n)` | solta `n` de uma vez (tiro, impacto, moeda pega) |
| `particleRate`, `particleCount` | quantas por segundo (ler e mudar) e quantas estão vivas |
| `HasAnimator()` | tem animador (nele ou num filho) |
| `PlayAnimation(nome, troca)` | toca a animação; `troca` = segundos de mistura (padrão 0.25). Pedir a que já toca não reinicia |
| `StopAnimation(troca)` | volta suavemente à pose de descanso |
| `animation` | nome da animação tocando (só leitura) |
| `animationSpeed`, `animationLoop` | velocidade (1 = normal) e repetir |
| `GetAnimations()` | lista com os nomes, ex.: `{ "Idle", "Walk", "Jump" }` |
| `color` | cor do material |
| `parent` | pai (`nil` = nenhum); `obj.parent = outro` muda |
| `Get(nome, padrao)`, `Set(nome, valor)`, `Has(nome)` | propriedades do objeto (as do Inspetor) |
| `script` | a instância do script **de outro objeto** (para chamar funções dele) |
| `IsValid()` | false se o objeto já foi destruído |
| `Destroy()` | destrói (com os filhos) |
| `id` | número único do objeto |

Usar um objeto destruído gera um erro claro. Na dúvida, confira antes com `obj:IsValid()`.

Exemplo de um script chamando outro:
```lua
function Inimigo:OnCollisionEnter(outro)
    if outro.script and outro.script.Renascer then
        outro.script:Renascer()
    end
end
```

### Scene

| | |
|---|---|
| `Scene.Find(nome)` | primeiro objeto com o nome, ou `nil` |
| `Scene.FindAll(nome)` | lista com todos os objetos com o nome |
| `Scene.Create(nome)` | objeto vazio novo |
| `Scene.CreatePrimitive("cube" \| "sphere" \| "plane", nome)` | primitiva com colisor |
| `Scene.Spawn(caminho, posicao)` | cria um prefab (`.vprefab`) ou modelo (`.obj/.gltf/.glb`) |
| `Scene.Destroy(obj)` | o mesmo que `obj:Destroy()` |
| `Scene.Raycast(origem, direcao, distancia, ignorar)` | `nil` ou `{ object, point, normal, distance }` |
| `Scene.OverlapSphere(centro, raio)` | lista de objetos com colisor dentro da esfera |
| `Scene.Load(caminho)` | troca de cena (no próximo frame) |
| `Scene.camera` | a câmera do jogo (abaixo) |

Objetos criados durante o jogo com script (por exemplo, um prefab) ganham o script sozinhos. O `Start` deles roda no frame seguinte.

Visual da cena (pelo script):

| Função | |
|---|---|
| `Scene.SetFog(ligada, inicio, fim, cor)` | névoa (início/fim em metros e cor `Vec3` são opcionais) |
| `Scene.SetExposure(valor)` | brilho geral da imagem (1 = normal) |
| `Scene.SetSkyIntensity(valor)` | brilho do céu e dos reflexos (anoitecer, caverna) |
| `Scene.SetTimeOfDay(h)`, `Scene.GetTimeOfDay()`, `Scene.SetTimeSpeed(h/min)`, `Scene.SetClouds(0..1)`, `Scene.IsNight()` | céu físico: hora do dia, tempo passando, nuvens |

Exemplo, explosão ao destruir:
```lua
function Barril:OnCollisionEnter(outro)
    if outro.name == "Tiro" then
        self.object:SetParticles("explosao")
        self.object:EmitParticles(80)
        self.object.opacity = 0.2
    end
end
```

### Scene.camera

| | |
|---|---|
| `position` | posição |
| `rotation` | `Vec3(inclinação, giro, 0)` em graus |
| `forward`, `right`, `up` | direções (a câmera olha para a frente = `forward`) |
| `fov` | campo de visão em graus |
| `LookAt(ponto)` | olha para o ponto |
| `ScreenRay(x, y)` | direção do raio que sai da câmera pelo pixel (x, y) da tela |

Quando a cena tem scripts, a câmera é deles: a câmera livre de teste (botão direito + WASD) só funciona em cenas **sem** scripts.

### Input

Teclado (nomes do SDL: `"W"`, `"A"`, `"1"`, `"Space"`, `"Shift"`, `"Ctrl"`, `"Alt"`, `"Enter"`, `"Esc"`, `"Tab"`, `"Left"`, `"Right"`, `"Up"`, `"Down"`, `"F1"`...):

| | |
|---|---|
| `Input.IsKeyDown(tecla)` | segurando |
| `Input.WasKeyPressed(tecla)` | só no frame em que apertou |
| `Input.WasKeyReleased(tecla)` | só no frame em que soltou |
| `Input.GetAxis(eixo)` | de -1 a 1: `"Horizontal"` (A/D, setas, analógico esquerdo), `"Vertical"` (W/S, setas, analógico esquerdo), `"MouseX"`, `"MouseY"`, `"LookX"`, `"LookY"` (analógico direito) |

Mouse (botões: 1 = esquerdo, 2 = meio, 3 = direito):

| | |
|---|---|
| `Input.IsMouseDown(botao)`, `Input.WasMousePressed(botao)` | botões |
| `local x, y = Input.MousePosition()` | posição em pixels dentro da tela do jogo |
| `local dx, dy = Input.MouseDelta()` | quanto andou neste frame |
| `Input.MouseWheel()` | rodinha |

Controle (gamepad). Botões por posição: `"A"` (ou `"South"`), `"B"`, `"X"`, `"Y"`, `"Start"`, `"Back"`, `"LB"`, `"RB"`, `"LS"`, `"RS"`, `"Up"`, `"Down"`, `"Left"`, `"Right"`:

| | |
|---|---|
| `Input.HasGamepad()` | há controle ligado |
| `Input.IsButtonDown(botao)`, `Input.WasButtonPressed(botao)` | botões |
| `local x, y = Input.LeftStick()`, `Input.RightStick()` | analógicos (y = +1 para cima) |
| `local l, r = Input.Triggers()` | gatilhos, de 0 a 1 |
| `Input.Rumble(fraco, forte, ms)` | vibrar |

No editor, teclado, mouse e controle só chegam ao jogo com o **painel da cena em foco** (Esc devolve o teclado ao editor).

### Audio

| | |
|---|---|
| `Audio.Play(caminho, volume, tom)` | efeito (WAV, MP3, FLAC) |
| `Audio.PlayAt(caminho, posicao, volume, tom)` | efeito 3D (mais baixo longe da câmera) |
| `Audio.PlayMusic(caminho, volume, repetir)` | música de fundo |
| `Audio.StopMusic()`, `Audio.SetMusicPaused(true/false)` | |
| `Audio.SetMusicVolume(v)`, `Audio.SetEffectsVolume(v)`, `Audio.SetMasterVolume(v)` | volumes separados (0 a 1), para a tela de opções |
| `Audio.GetMusicVolume()`, `Audio.GetEffectsVolume()`, `Audio.GetMasterVolume()` | |
| `Audio.supportsOgg` | `true` se este build toca `.ogg` (vem ligado; depende do `stb_vorbis.c` em `External/stb`) |

### UI (textos e botões na tela)

Chame **todo frame**, dentro do `Update`. Coordenadas em pixels, a partir do canto de cima à esquerda.

| | |
|---|---|
| `UI.Width()`, `UI.Height()` | tamanho da tela do jogo |
| `UI.Text(texto, x, y, tamanho, cor, alfa)` | texto com sombra (tamanho padrão 24) |
| `UI.TextCentered(texto, y, tamanho, cor, alfa)` | centralizado na tela |
| `UI.Measure(texto, tamanho)` | largura do texto em pixels |
| `UI.Rect(x, y, largura, altura, cor, alfa)` | retângulo |
| `UI.Button(texto, x, y, largura, altura, tamanho)` | desenha e devolve `true` no frame do clique (ou Enter / botão A com ele em foco) |
| `UI.Toggle(texto, valor, x, y, largura, altura)` | caixa de marcar: devolve o valor novo |
| `UI.Slider(texto, valor, min, max, x, y, largura, altura)` | barra deslizante: devolve o valor novo |
| `UI.Select(texto, indice, { "A", "B" }, x, y, largura, altura)` | lista de escolha (setas mudam): devolve o índice novo (começa em 1) |
| `UI.Panel(x, y, largura, altura)` | fundo de janela de menu |
| `UI.Image(caminho, x, y, largura, altura, alfa)` | imagem do projeto (logo, ícone, retrato) |
| `UI.BackPressed()` | Esc ou botão B neste frame (voltar) |
| `UI.FocusFirst()` | põe o foco no primeiro item (ao abrir um menu) |

Os itens de menu funcionam com **mouse, teclado e controle**: setas/WASD ou direcional/analógico mudam o item aceso (na ordem em que são chamados), Enter/Espaço/A aperta, esquerda/direita mudam sliders, caixas e listas.

```lua
self.volume = UI.Slider("Música", self.volume, 0, 1, x, y, 400, 50)
self.telaCheia = UI.Toggle("Tela cheia", self.telaCheia, x, y + 60, 400, 50)
self.dificuldade = UI.Select("Dificuldade", self.dificuldade, { "Fácil", "Normal", "Difícil" }, x, y + 120, 400, 50)
```

### Time, Game e Log

| | |
|---|---|
| `Time.dt`, `Time.time`, `Time.frame` | duração do frame (já com a velocidade do tempo), segundos desde o início, número do frame |
| `Time.unscaledDt` | duração real do frame (anda mesmo pausado: animações de menu) |
| `Time.SetScale(v)`, `Time.GetScale()` | velocidade do tempo do jogo (0,5 = câmera lenta) |
| `Game.SetPaused(true/false)`, `Game.IsPaused()` | pausa: física, animações, partículas e o `dt` param; interface e `Input` seguem |
| `Game.SetFullscreen(true/false)`, `Game.IsFullscreen()` | tela cheia (no editor só avisa) |
| `Game.data` | tabela livre que **passa de uma cena para outra** (pontos, vidas, fase atual) |
| `Game.LoadScene(caminho)` | o mesmo que `Scene.Load` |
| `Game.Message(texto, segundos)` | aviso no meio da tela (some sozinho; padrão 2,5 s) |
| `Game.Quit()` | fecha o jogo (no editor: para o Play) |
| `Log(...)`, `print(...)` | mostra no Console |

Também estão disponíveis as bibliotecas padrão `math`, `string`, `table`, `utf8`, `coroutine`, `os.time`/`os.clock` e `debug`. Os scripts não têm acesso a arquivos (`io`) nem aos comandos do sistema.

### Save (salvar o jogo)

| | |
|---|---|
| `Save.Set(chave, valor)`, `Save.Get(chave, padrao)` | dados do save atual: números, textos, `true/false`, `Vec3` e tabelas (listas e tabelas dentro de tabelas) |
| `Save.Has(chave)`, `Save.Remove(chave)`, `Save.Clear()` | |
| `Save.Write(nome)`, `Save.Read(nome)` | grava / lê o save atual (nome padrão `"auto"`; letras, números, `_` e `-`) |
| `Save.WriteTable(nome, tabela)`, `Save.ReadTable(nome)` | tabelas avulsas sem mexer no save atual (opções, recorde); `ReadTable` devolve `nil` se não existe |
| `Save.Exists(nome)`, `Save.Delete(nome)`, `Save.List()` | |

Os saves são arquivos `.vsave` (JSON). No jogo exportado ficam na pasta de dados do usuário (no Windows, `%APPDATA%\VertexGames\<jogo>\saves`); testando no editor, na pasta `Saves` do projeto (que não vai para o jogo exportado). A gravação é segura: um travamento no meio não estraga o save anterior.

```lua
-- guardar
Save.Set("fase", 3)
Save.Set("posicao", self.object.position)
Save.Set("inventario", { "espada", "chave" })
Save.Write("slot1")

-- continuar
if Save.Read("slot1") then
    self.object.position = Save.Get("posicao", Vec3.zero)
end
```

### Terreno, juntas e veículo (campos do GameObject)

| | |
|---|---|
| `obj:HasTerrain()`, `obj:TerrainHeight(x, z)` | altura do terreno (no mundo) em x, z; `nil` fora dele |
| `Scene.TerrainHeight(x, z)` | o mesmo, procurando em todos os terrenos |
| `obj:TerrainLayerAt(x, z)`, `Scene.TerrainLayer(x, z)` | camada pintada que mais aparece no chão em x, z: 1 a 8 (`nil` fora, num buraco ou sem camadas). Bom para som de passos: `if Scene.TerrainLayer(p.x, p.z) == 2 then Audio.Play(somPedra) end` |
| `Scene.WaterHeight(x, z)` | altura da superfície da água em x, z (sem as ondas), ou `nil` fora da água. Ex.: `local agua = Scene.WaterHeight(p.x, p.z); if agua and p.y < agua then -- molhado end` |
| `obj:HasJoint()`, `obj:BreakJoint()` | tem junta / solta a junta (corda cortada, porta arrancada) |
| `obj.jointMotor`, `obj.jointMotorSpeed` | liga o motor e a velocidade (graus/s na dobradiça, m/s no trilho) |
| `obj:HasVehicle()` | é um veículo |
| `obj.vehicleThrottle`, `obj.vehicleSteering` | acelerador (-1 ré a 1) e volante (-1 esquerda a 1 direita) |
| `obj.vehicleBrake`, `obj.vehicleHandbrake` | freio e freio de mão (0 a 1) |
| `obj.vehicleSpeed`, `obj.vehicleRpm`, `obj.vehicleGear` | velocidade (km/h), rotação e marcha (só leitura) |

## Exemplos prontos (Assets/Scripts)

| Script | O que faz | Objeto |
|---|---|---|
| `JogadorPlataforma.lua` | anda em relação à câmera, pula, vidas, placar, volta ao início ao cair | corpo Dynamic com "Travar rotação" |
| `CameraTerceiraPessoa.lua` | segue o alvo, gira com o botão direito ou o analógico direito, não atravessa paredes | qualquer objeto (um vazio "Camera") |
| `InimigoPersegue.lua` | persegue o alvo quando chega perto, volta para casa, tira vida ao encostar | corpo Dynamic com "Travar rotação" |
| `Moeda.lua` | gira e soma pontos ao ser pega | colisor marcado como Gatilho |
| `Porta.lua` | abre quando o jogador chega perto com moedas suficientes | corpo Kinematic |
| `Chegada.lua` | mostra "Você venceu!" e troca de cena | colisor marcado como Gatilho |
| `Menu.lua` | tela de título com botões Jogar / Sair | objeto vazio numa cena de menu |
| `JogadorAnimado.lua` | anda e pula com o controlador de personagem e troca Idle/Walk/Jump no modelo filho | colisor cápsula + corpo Character |
| `Pausa.lua` | Esc / P / Start pausa e mostra Continuar, Opções, Menu principal e Sair | objeto vazio na cena do jogo |
| `Opcoes.lua` | volume da música e dos efeitos e tela cheia, guardados no save `opcoes` | objeto vazio chamado "Opcoes" |
| `GameOver.lua` | fim de jogo com recorde guardado: Tentar de novo / Menu | objeto vazio chamado "GameOver" |
| `DirigirCarro.lua` | dirige o carro (W/S, A/D, Espaço = freio de mão, R desvira) e mostra o velocímetro | objeto com Veículo |

As cenas `Assets/Scenes/plataforma.vscene` e `Assets/Scenes/menu.vscene` usam os primeiros; `Assets/Scenes/personagem.vscene` usa o `JogadorAnimado.lua` (escada, rampa, luzes e o boneco animado). A plataforma também tem pausa, opções, fim de jogo e "Continuar" no menu (o progresso é salvo ao pegar moedas). `Assets/Scenes/mundo.vscene` tem terreno com morros, o carro (`DirigirCarro.lua`), portão na dobradiça, pêndulo de corrente, plataforma na mola e um moinho com motor. Projetos novos criados no editor já vêm com estes scripts em `Assets/Scripts`.

### Linha do Tempo

| | |
|---|---|
| `o:PlayTimeline(nome)` | toca do começo (sem nome = a primeira) |
| `o:PauseTimeline(nome)`, `o:ResumeTimeline(nome)`, `o:StopTimeline(nome)` | pausar, continuar, parar |
| `o:IsTimelinePlaying(nome)`, `o:GetTimelineTime(nome)` | está tocando? em que hora? |
| `o:SetTimelineTime(nome, segundos)` | põe numa hora e aplica |

A linha do tempo avisa `Terminou` no fim e os eventos das trilhas de Evento (`OnWorldEvent` e Reações ouvem).

### Movimento (estados e IK)

```lua
local m = self.object:FindAnimated()
if m.movementState == "caindo" then ... end      -- parado, andando, correndo, pulando, caindo, aterrissando
m:HeadLookAt(Scene.Find("Jogador"))               -- a cabeca olha; m:StopHeadLook()
m:SetIKTarget("maoDireita", Scene.Find("Alavanca"))  -- m:ClearIKTarget("maoDireita")
m:PlayAnimationOnce("Attack")                     -- por cima do Movimento, depois volta
```

`m.autoAnimate`, `m.feetIK`, `m.movementSpeed`, `m:IsAnimationFinished()`. Tudo em [docs/Movimento.md](Movimento.md).

### Movimento suave

```lua
Suave(self.gameObject):MoverPor(Vec3(0, 2, 0), 1):Curva("voltar"):Esperar(0.5):Girar(Vec3(0, 180, 0), 1)
Suave.UI("titulo"):De(-400, 0):Mover(0, 0, 0.4):Junto():Aparecer(0.4):TempoReal()
Suave.Camera():Zoom(40, 0.5):VaiEVolta(1)
Suave.Valor(100, 0, 2, function(v) Game.data.vida = math.floor(v) end)
```

Passos: `Mover`, `MoverPor`, `Girar`, `GirarPor`, `Escalar`, `Cor`, `Luz`, `Transparencia`, `Sumir`, `Aparecer`, `Zoom`, `De`, `Esperar`, `Depois(fn)`; jeito: `Curva`, `Junto`, `Repetir`, `VaiEVolta`, `TempoReal`, `Pausar`, `Continuar`, `Parar`, `Rodando`. Tudo em [docs/MovimentoSuave.md](MovimentoSuave.md).

### Ouvir eventos de qualquer objeto

Um script pode ouvir o que as mecânicas de **qualquer** objeto avisam (é o que as Reações usam):

```lua
function MeuScript:OnWorldEvent(fonte, tipo, evento, valor)
    if evento == "Abriu" and fonte.name == "Porta do cofre" then
        Game.Message("O cofre abriu!", 3)
    end
end
```

`fonte` é o objeto que avisou, `tipo` é a mecânica ("Porta") e `valor` é o que ela mandou junto (quem abriu, o item coletado...).
