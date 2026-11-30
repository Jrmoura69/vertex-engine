# Vertex Engine

Engine 3D em C++20 com SDL3 + OpenGL 3.3 core, desenhando por uma camada gráfica própria (RHI) que prepara a chegada do Vulkan.

Recursos atuais:
- **Instalador e pacotes**: `.deb` e `.tar.gz` no Linux, instalador `.exe` e `.zip` no Windows (`cpack`), com compilação automática no GitHub (veja `docs/Pacotes.md`)
- **Modo toque** para celular, tablet e telas de toque: 1 dedo gira a cena, 2 dedos arrastam e dão zoom, segurar abre o menu, arranjo de celular com um painel por vez (veja `docs/Mobile.md`)
- **Aprender dentro do editor**: tutorial passo a passo e 21 guias (Hub → Aprender, *Ajuda → Guias e tutoriais*), e 8 modelos de projeto
- **Salvamento automático e recuperação** depois de uma queda, e **versão nos arquivos** com conversão automática (veja `docs/Arquivos.md`)
- **Exportar o jogo** pelo editor: pasta pronta com `MeuJogo.exe`, só os assets usados (ou tudo num `Data.vpak`) e script de instalador
- **Scripts Lua 5.4** (sem recompilar): `Start`, `Update(dt)`, `OnCollisionEnter`, variáveis no inspetor, recarga ao salvar (manual em `docs/ScriptsLua.md`)
- **Editor visual (`Vertex_Editor`)**: projetos, cena num painel, hierarquia, inspetor, assets, console, gizmos, desfazer/refazer (veja "Editor")
- Janela, game loop com delta time de alta precisão, tela cheia (F11)
- Renderer PBR (Cook-Torrance), luz direcional, luz ambiente hemisférica
- Sombras com shadow map + PCF (bordas suaves)
- Tone mapping ACES + correção de gamma
- Texturas (PNG/JPG/BMP/TGA...) com mipmaps e sRGB
- Primitivas: cubo, plano, esfera, triângulo
- **Modelos 3D** em `.obj` (+ `.mtl`) e **glTF 2.0** (`.gltf` / `.glb`, com texturas embutidas)
- **Áudio:** efeitos, som 3D e música (WAV, MP3, FLAC)
- **Texto e interface 2D:** fontes `.ttf`, com acentos, e retângulos
- Hierarquia pai/filho entre objetos
- **Física com Jolt Physics:** corpos que giram, tombam e rolam, rampas, quique, atrito, gatilhos, eventos de contato, raycast
- **Controle (gamepad):** Xbox, PlayStation, Switch Pro e genéricos, com vibração
- **Ferramentas de depuração (Dear ImGui):** inspetor de objetos, luz, física (F1)
- **Cenas e prefabs em arquivo** (`.vscene`, `.vprefab`, em JSON): salvar, abrir, trocar de fase durante o jogo
- **Configurações salvas em JSON** e **ECS (EnTT)** disponível na cena
- Cena com GameObjects, Transform, Material
- Input (teclado/mouse) e câmera livre estilo editor
- Lógica por objeto com `SetUpdateCallback`
- Screenshot (F12) e contador de FPS no título

## Compilando

Precisa de **CMake 3.20+** e de um compilador com **C++20** (Visual Studio 2022, GCC 11+, Clang 14+).

**Apague a pasta `build/` antiga antes** de configurar de novo.

### Visual Studio
1. *Arquivo → Abrir → Pasta* e escolha a pasta `Vertex`, **ou**
2. No terminal:
   ```
   cmake -S . -B build
   cmake --build build --config Debug
   ```
   Abra `build/VertexEngine.sln`. O `Vertex_Engine` já é o projeto de inicialização (F5 funciona).
   O `Vertex_Player` (o executável dos jogos exportados) é compilado junto com o editor.
   Para abrir o editor: botão direito em `Vertex_Editor` → *Definir como Projeto de Inicialização*, ou rode `build/bin/Debug/Vertex_Editor.exe`.

### Linux / macOS
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/Vertex_Engine
./build/bin/Vertex_Editor
```
No Linux o SDL precisa dos pacotes de desenvolvimento do X11/Wayland/OpenGL (veja `External/SDL3-3.4.16/docs/README-linux.md`).

**Vulkan (opcional):** para compilar o backend Vulkan é preciso o compilador de shader `glslangValidator`, que vem no [Vulkan SDK](https://vulkan.lunarg.com/) no Windows e no pacote `glslang-tools` no Linux. Sem ele, o CMake avisa e compila só com OpenGL. Veja [docs/RHI.md](docs/RHI.md).

O executável, as DLLs do SDL e as pastas `Shaders/` e `Assets/` vão todos para `build/bin/` (ou `build/bin/Debug/` no Visual Studio).

**A primeira compilação demora** (vários minutos): a Jolt Physics tem ~150 arquivos e o SDL outros tantos. Depois disso só recompila o que você mudar. Para compilar bem mais rápido, sem a Jolt, usando a física simples da própria engine:
```
cmake -S . -B build -DVERTEX_USE_JOLT=OFF
```

## Editor (Vertex_Editor)

**Vertex Editor (camada própria).** O editor tem identidade e arquitetura próprias. O Dear ImGui é só a infraestrutura de desenho; os painéis usam os componentes da Vertex em `Editor/Framework/`:

- **Componentes:** `VertexWindow`, `VertexPanel`, `VertexToolbar`, `VertexMenuBar`, `VertexButton`, `VertexIcon`, `VertexTab`, `VertexInspector`, `VertexProperty`, `VertexAssetBrowser`, `VertexDockspace`, `VertexNotification`, `VertexModal`, `VertexContextMenu`.
- **Comandos:** os menus, a barra principal e os atalhos saem da mesma lista. Os atalhos podem ser trocados em *Preferências > Atalhos*, com aviso quando uma tecla já estava em uso.
- **Temas:** paleta "Vertex Escuro" (`#0A0F14`, `#111821`, `#1A2330`, ciano `#00B8FF`, seleção `#0080FF`, texto `#E5EDF5`), mais 3 temas e ajuste fino de cada cor.
- **Arranjos:** salvos com nome e restauração do padrão.
- **Ferramentas:** são módulos (`VxTool`). O Editor de Terreno e o Editor de Folhagem já funcionam assim.
- **Viewport:** modo arame/sombreado, seleção múltipla (Ctrl/Shift+clique, inclusive na hierarquia), menu de contexto com o botão direito.
- **Hierarquia:** travar seleção pelo cadeado, reordenar arrastando (acima/abaixo/dentro).
- **Navegador de Conteúdo:** árvore de pastas, voltar/avançar, grade ou lista, filtro por tipo, importar, renomear, duplicar, apagar com confirmação, pré-visualização e **materiais em arquivo (`.vmat`)**, que você solta num objeto para aplicar.
- **Avisos e estado:** avisos no canto da tela; a janela, os painéis e as preferências reabrem como estavam.

Detalhes e como criar comandos e ferramentas em [docs/VertexEditor.md](docs/VertexEditor.md).

**Começando:** o [tutorial](docs/Tutorial.md) monta um jogo de plataforma do zero, passo a passo, até exportar.

Programa separado do jogo, onde a fase é montada com o mouse. O código fica em `Editor/` e **não vai junto no jogo**.

**Visual.** Tema próprio com as cores da logo (fundo azul-noite, destaque em azul elétrico, texto prateado), títulos das seções em negrito e ícones desenhados em vetor (não dependem de fonte nem de imagens): na barra de Play, nas ferramentas da cena, nos objetos da hierarquia (pelo tipo: cubo, esfera, luz, terreno, carro, script...), nos arquivos do painel Assets e nas seções do inspetor. No Play a cena ganha uma moldura azul e o botão Parar fica aceso. Os campos X, Y e Z têm faixas vermelha, verde e azul; a hierarquia e os Assets têm **busca** (o Assets procura no projeto inteiro, sem diferenciar maiúsculas nem acentos); o **olho** ao lado de cada objeto na hierarquia mostra/esconde (com desfazer); as abas têm ícone; e a **barra de status** embaixo mostra a cena (com * se não salva), a última mensagem do console, avisos e erros (clique abre o console), FPS e quantos objetos foram desenhados. Os **Assets** aparecem em grade com miniaturas (imagens e uma prévia 3D de cada modelo, com tamanho ajustável) ou em lista. **Preferências** (*Editar > Preferências*, Ctrl+,): tamanho da interface (85% a 200%), tema escuro ou claro e cinco cores de destaque, salvos entre as sessões. Tudo fica em `Editor/EditorTheme.cpp` (cores em `Theme::Apply`, ícones em `Theme::DrawIcon`). Para tirar fotos do editor: `--frames 40 --screenshot foto.png --select Objeto --focus Assets`.

**Projetos.** Ao abrir, aparece a janela *Projetos*: os recentes em cartões (clique abre; o X tira da lista) e os **modelos** de projeto novo: *Vazio*, *Plataforma 3D* (menu, fase, pausa, opções e fim de jogo), *Carro e terreno* e *Personagem*. O modelo copia as cenas de exemplo e tudo o que elas usam (modelos, texturas, sons) para o projeto. Também dá para abrir uma pasta. Cada jogo fica numa pasta própria, fora da engine:

```
MeuJogo/
  Projeto.vproject    nome e cena inicial
  Assets/             Models/ Textures/ Sounds/
  Scenes/             main.vscene (criada com chão, cubo, câmera e sol)
  Prefabs/
```

Os caminhos nas cenas são relativos à pasta do projeto, então ela pode ser copiada para outro PC. Os projetos recentes ficam na lista (em *Arquivo → Projetos recentes* também). Também dá para abrir direto: `Vertex_Editor C:/Jogos/MeuJogo`.

**Painéis** (encaixáveis; *Janela → Restaurar arranjo padrão* volta ao início):
- **Cena**: a cena desenhada pela câmera do editor, com grade no chão (eixo X vermelho, Z azul) e a câmera do jogo desenhada como uma pirâmide branca.
- **Hierarquia**: criar (botão *+ Criar* ou botão direito), renomear (duplo clique ou F2), duplicar, apagar e arrastar um objeto para dentro de outro (soltar no espaço vazio tira do pai).
- **Inspetor**: nome, ativo, sombra, posição/rotação/escala, malha (primitiva ou modelo), material (cor, metálico, rugosidade, textura), colisor (adicionar, trocar, ajustar à malha, remover), corpo físico, comportamentos e propriedades, e *Salvar como prefab*. Sem nada selecionado mostra a cena: fundo, luz ambiente, sol, sombras e a câmera do jogo.
- **Assets**: as pastas do projeto. Arraste um modelo ou prefab para a cena (ou para a hierarquia), uma imagem para um objeto na cena ou para o campo *Textura* do inspetor. Duplo clique numa cena abre. Para **importar**, arraste arquivos do Windows Explorer para a janela do editor: eles são copiados para a pasta aberta no painel.
- **Console**: tudo o que a engine escreve (informações, avisos em amarelo, erros em vermelho), com filtro.

**Mouse e teclado no painel da cena:**

| Ação | Como |
|---|---|
| Olhar / voar | botão direito segurado + mouse; W A S D, Q E (Shift = rápido, rodinha = velocidade) |
| Arrastar a vista | botão do meio |
| Girar em volta | Alt + botão esquerdo |
| Aproximar | rodinha |
| Selecionar | clique (o 1º clique pega o modelo inteiro, o 2º a parte) |
| Mover / girar / escalar | W / E / R e arrastar as setas; *Encaixe* (ou Ctrl segurando) anda em passos |
| Focar no selecionado | F |
| Duplicar / apagar | Ctrl+D / Delete |
| Desfazer / refazer | Ctrl+Z / Ctrl+Y (vale para qualquer alteração) |
| Salvar / salvar como | Ctrl+S / Ctrl+Shift+S |
| Nova cena / abrir | Ctrl+N / Ctrl+O |
| Play / parar | Ctrl+P (ou o botão ▶ no meio da barra de menus) |
| Pausar / avançar um frame | Ctrl+Shift+P / Ctrl+Alt+P |
| Testar em janela separada | F5 (abre o `Vertex_Engine` com a cena como está, sem precisar salvar) |

Fechar o editor, abrir outra cena ou outro projeto com alterações não salvas pergunta antes. No Linux, se o diálogo de arquivos do sistema não abrir (falta `zenity` ou o portal), o editor pede o caminho numa caixa de texto.

**Play dentro do editor.** O botão **▶ Play** (Ctrl+P) roda o jogo no painel da cena, pela **câmera do jogo**: física, comportamentos (`ImpactSound`, `Orbiter`, `TriggerFeedback`, os mesmos do `Vertex_Engine`), som e a câmera livre do jogo padrão (botão direito + WASD). **■ Parar** volta a cena exatamente como estava antes do Play, porque o editor guarda uma cópia da cena (o mesmo texto do `.vscene`) ao apertar Play e a recarrega ao parar.
- Durante o Play a cena ganha uma **moldura azul** e o inspetor avisa: dá para mexer em tudo (testar valores), mas tudo volta ao parar. Nada entra no desfazer, e salvar fica bloqueado até parar.
- **Pausar** congela o jogo; **▶| Frame** avança um frame de 1/60 s. Pausado, dá para selecionar e mexer com o gizmo.
- Teclado, mouse e controle só chegam ao jogo **com o painel da cena em foco** (ele ganha o foco ao dar Play; clique nele para voltar). **Esc** solta o foco e devolve o teclado ao editor.
- `Vertex_Editor <projeto> --play` já abre jogando.

**Câmera do jogo.** Fica no topo da hierarquia (e é a pirâmide branca na cena; clicar nela também seleciona). Selecionada: o inspetor mostra posição, direção, campo de visão e planos; W/E movem e giram com o gizmo; o canto da cena mostra a **prévia** do que o jogador verá. *Usar a vista do editor* copia a posição da sua vista para ela.

**Scripts Lua.** No inspetor, seção **Script (Lua)**: *+ Novo script* cria o arquivo em `Assets/Scripts` (já com `Start`, `Update` e `OnCollisionEnter` comentados), *Editar o código* abre no editor de texto do sistema e as variáveis de `props` aparecem logo abaixo para ajustar por objeto. Também dá para arrastar um `.lua` do painel Assets para o objeto (na hierarquia, na cena ou no inspetor). Salvou o arquivo, o editor recarrega na hora, inclusive no Play, mantendo os valores do jogo. Erros aparecem no Console com arquivo e linha, sem derrubar nada. No Play, `Scene.Load` troca de cena só dentro do Play, e `Game.Quit` para o Play.

**Luzes.** *+ Criar → Luz pontual (lâmpada)* ou *Spot (lanterna)*, ou a seção **Luz** do inspetor em qualquer objeto: cor, intensidade, alcance e, no spot, abertura e borda suave. Na cena aparecem como um ícone redondo (lâmpada ou holofote, na cor da luz) que seleciona com um clique; selecionada, mostra o alcance (ou o cone). A câmera do jogo também tem ícone. Até 8 luzes ao mesmo tempo (as mais perto da câmera). Por enquanto só o sol faz sombra.

**Animação com esqueleto.** Arraste um `.glb`/`.gltf` com esqueleto para a cena: o objeto principal ganha um **Animador** (seção *Animação* do inspetor) com a animação inicial, *Tocar ao iniciar*, *Repetir*, *Velocidade* e o botão **Pré-visualizar** (anima no próprio editor, sem dar Play). Nos scripts: `obj:PlayAnimation("Walk")` troca com mistura suave.

**Colisores e personagem.** O colisor pode ser **caixa, esfera, cápsula, cilindro ou malha** (a malha usa os triângulos do próprio objeto, ótima para cenário). O corpo **Character** é o controlador de personagem: o script só diz a velocidade e a engine cuida da gravidade, sobe degraus e rampas (até o *Degrau máximo* e a *Rampa máxima* do inspetor) e não deixa tombar. A cena `Assets/Scenes/personagem.vscene` mostra tudo junto.

**Visual.** Sem nada selecionado, o inspetor mostra também **Céu** (cor, gradiente calculado com disco do sol, ou foto 360), **Névoa** e **Pós-processamento** (exposição, bloom, anti-serrilhado FXAA, contraste, saturação, tom e vinheta). No material, *Relevo, brilho e transparência* tem normal map, mapa de metal/aspereza, brilho próprio (neon, lava), repetir textura, sólido/recorte/translúcido e dois lados. Luzes têm *Faz sombra*. *+ Criar → Efeito de partículas* traz fogo, fumaça, faíscas, chuva, explosão e magia prontos; a seção *Partículas* do inspetor ajusta tudo e *Pré-visualizar* mostra no editor. A cena `Assets/Scenes/visual.vscene` mostra tudo junto.

**Editor de cenário (terreno).** *+ Criar → Terreno* faz um chão **plano** e já liga o **modo terreno**: uma barra de ferramentas com ícones aparece no canto da cena e é só desenhar com o mouse. Pincéis: **Subir**, **Descer**, **Suavizar**, **Nivelar**, **Rampa** (arraste de um ponto a outro: estrada reta), **Ruído** (rugosidade natural), **Terraços** (degraus), **Erosão** (a terra escorre morro abaixo), **Buraco** (tira o chão e a colisão: entrada de caverna), **Pintar** e **Folhagem**. Atalhos: `1` a `0` e `-` escolhem o pincel, `[` e `]` mudam o tamanho, `Shift+[`/`]` a força, Shift segurado suaviza, Ctrl inverte (desce, tapa o buraco, apaga a pintura) e Esc sai do modo; cada pincelada é um passo do Ctrl+Z. O contorno do pincel acompanha o relevo (com sombra, para aparecer em qualquer chão) e mostra até onde a força é total. No inspetor: raio, força, borda suave, círculo ou quadrado com giro e **formato tirado de uma imagem** (solte um PNG: o claro vira a forma, como uma cratera). **Camadas de textura:** até 8 (grama, terra, pedra, areia, neve, cascalho...), cada uma com repetição em metros, cor e **relevo** (solte um normal map em *Relevo...*); arraste a imagem para a miniatura, escolha a camada e pinte. *Mistura pela altura* faz a textura mais clara (pedrinhas, pedra) aparecer nas frestas da outra em vez de virar borrão, e *Quebrar repetição* mistura uma segunda leitura girada da textura para sumir o padrão de azulejo de longe; *Pintura automática* pinta sozinho pela altura e inclinação (pedra nas encostas, areia nas partes baixas). Em *Tamanho e relevo*: pontos, tamanho, altura máxima, aplainar numa altura, gerar morros e importar alturas de uma imagem em tons de cinza.

**Folhagem.** Em *Folhagem → + Folhagem* escolha Grama, Flores, Arbusto, Pinheiro, Árvore ou Pedra (malhas prontas, com cor) ou solte um modelo seu (.glb/.obj) em *Modelo*. Com o pincel **Folhagem** (`-`) é só passar o mouse: planta respeitando a densidade (plantas por m²), sem amontoar, só onde a inclinação deixa e nunca num buraco; Ctrl arranca (Ctrl+Shift arranca todos os tipos). Cada tipo tem tamanho mínimo/máximo sorteado, deitar com o chão, vento, sombra, **sólido** (tronco que bloqueia carro e personagem, com a Jolt), tom e distância em que some (encolhe aos poucos). *Preencher* planta no terreno todo ou só onde uma camada está pintada (grama só na grama, pedras só na pedra). Tudo é desenhado **em lote** (instancing por pedaços de 16 m, que somem quando estão longe ou atrás da câmera): a cena de exemplo tem ~40 mil plantas.

**Água.** *+ Criar → Água (lago)* ou, no inspetor do terreno, *Encher com água* numa altura: um plano com ondas que fica na altura do objeto; onde o chão está abaixo vira lago, o resto some embaixo da terra. Ajustes: tamanho, cor rasa e funda, transparência (metros que se enxerga), altura/tamanho/velocidade das ondas, reflexo do céu e espuma na beira. O shader usa a profundidade da cena para saber o fundo (raso claro, fundo escuro, espuma onde encosta), reflete o céu pelo ângulo (Fresnel) e brilha com o sol. A cena `natureza.vscene` mostra tudo junto (lago, serra com neve, trilha, 6 camadas e folhagem).

**Linha do Tempo.** Anime no tempo (porta, elevador, luz, câmera de cutscene, som e eventos) com régua e quadros-chave. No modo **Gravar** é só mexer nos objetos na cena; **Ver pela câmera** grava cutscenes voando com a vista. Veja [docs/LinhaDoTempo.md](docs/LinhaDoTempo.md).

**Movimento suave.** `Suave(obj):MoverPor(Vec3(0,1,0), 0.4):Junto():Sumir(0.4)` anima objetos, elementos de UI, a câmera ou um número com curvas (suave, voltar, mola, quicar...), em sequência ou juntos, repetindo ou indo e voltando, até com o jogo pausado. Também vem nos blocos, nas Reações e na mecânica *Movimento contínuo* (plataforma que vai e volta, moeda flutuando e girando). Veja [docs/MovimentoSuave.md](docs/MovimentoSuave.md).

**Movimento.** Ligue *Animar sozinho* no Inspetor e o personagem troca sozinho entre parado, andando, correndo (misturando os dois pela velocidade, sem os pés patinarem), pulando, caindo e aterrissando. O IK põe cada pé no degrau ou na rampa (o quadril desce quando precisa), vira a cabeça para um alvo e leva a mão até uma alavanca (`obj:SetIKTarget("maoDireita", alavanca)`). Os ossos são achados pelo nome (Mixamo, Blender, português). O Smart Setup já liga para modelos com pernas. Veja [docs/Movimento.md](docs/Movimento.md).

**RHI (camada gráfica).** O renderizador não chama mais OpenGL: pede texturas, framebuffers, buffers e desenhos para a RHI (`Engine/RHI`), e só o backend (`Engine/RHI/OpenGL`) fala com a placa. A troca não mudou nenhum pixel (16 fotos de 8 cenas iguais antes e depois) e deixa o caminho pronto para o backend Vulkan (puro, com volk e VMA), com o OpenGL como plano B. O Vulkan está completo (etapa 4): o editor, o jogo e os jogos exportados abrem com Vulkan quando a placa tem Vulkan 1.3 e voltam sozinhos para o OpenGL quando não tem. Dá para forçar com `--vulkan` ou `--gl` (ou em Editar > Preferências > Gráficos). As 8 cenas de exemplo saem iguais nos dois. Para o celular, o mesmo backend OpenGL roda em **OpenGL ES 3.0** (`--gles`), com as 8 cenas idênticas ao OpenGL 3.3. `VERTEX_FIXED_TIME=1` deixa as imagens iguais entre execuções para comparar versões. Veja [docs/RHI.md](docs/RHI.md).

**Reações.** No Inspetor, aba Reações: "Quando a porta abrir → acender a luz e mostrar um aviso", sem programar, com sugestões pelo tipo do objeto. Por baixo vira script visual (dá para abrir em blocos). Veja [docs/Reacoes.md](docs/Reacoes.md).

**Desempenho automático.** O renderizador não desenha o que está fora da câmera (frustum culling, também nas sombras e na folhagem), e cópias do mesmo modelo usam uma malha só na placa. Veja [docs/Desempenho.md](docs/Desempenho.md).

**Iluminação indireta, céu físico e LOD.** Céu físico com hora do dia, nuvens, estrelas e ciclo de dia e noite; luz ambiente vinda do céu; sondas de luz (luz e reflexo de salas e túneis); SSAO; LOD automático das malhas e impostores da folhagem. Veja [docs/Iluminacao.md](docs/Iluminacao.md).

**Jogo de corrida de exemplo.** O modelo *Corrida realista* da tela inicial abre `Assets/Scenes/corrida.vscene`: pista de 1,5 km entre morros, lago e floresta (104 mil plantas), 3 voltas contra 2 rivais com IA, HUD com tempo, posição e minimapa, som de motor e pneu. Tudo é gerado por `Tools/corrida` — veja [docs/Corrida.md](docs/Corrida.md).

**Juntas e veículos.** *+ Criar → Carro* monta um carro pronto para dirigir. Qualquer objeto com colisor tem a seção *Junta* (solda, dobradiça, bola, corda, mola, trilho, com limites e motor) e uma caixa Dynamic pode virar *Veículo*. Em *Sombras*, "Seguir a câmera (em cascata)" cobre cenários grandes.

**Telas e save.** Os scripts `Pausa.lua`, `Opcoes.lua` e `GameOver.lua` são telas prontas (ligue num objeto vazio); os menus funcionam com mouse, teclado e controle. `Save.Write`/`Save.Read` guardam o progresso. O jogo exportado abre cada cena com uma **tela de carregamento** (imagem opcional em *Configurações do jogo*).

A fase 6 do roteiro está completa.

## Gameplay Composer (mecânicas sem programar)

No Inspetor, **Adicionar mecânica** coloca peças prontas no objeto: Interagível, Porta (trancada, exige chave), Coletável, Inventário, Área de gatilho e Ligar/Desligar. Cada uma tem parâmetros e **Conexões** ("Quando *Abriu* → *Lâmpada*: *Ligar*"). O código Lua de cada mecânica pode ser aberto e personalizado (cópia no projeto). Detalhes e como criar mecânicas novas: `docs/GameplayComposer.md`.

## Vida, percepção e navegação

Componentes **Vida** (dano, cura, morte, times) e **Agente de navegação** (anda sozinho desviando de obstáculos), visão com linha de visada (`obj:CanSee`) e navegação gerada a partir dos colisores (Inspetor sem seleção → Navegação). As mecânicas **Inimigo**, **Causar dano** e **Barra de vida** usam essas peças. Detalhes: `docs/VidaNavegacao.md`.

## Vertex Smart Setup

Arraste um modelo para a cena e a Vertex oferece **Criar Personagem Jogável** ou **Criar Inimigo** (cápsula do tamanho do modelo, corpo Character, controle, câmera em terceira pessoa, animações reconhecidas pelo nome, Vida e Inventário), **Criar Veículo** (acha as 4 rodas, põe cada uma num pivô, física de carro, controle e velocímetro), **Criar Porta** (dobradiça na ponta) ou **Criar Coletável**, num passo só. O Inventário fica guardado entre cenas e no save. Detalhes: `docs/SmartSetup.md`.

## Tela inicial (Hub de projetos)

Sem projeto aberto, a Vertex mostra só a tela inicial, ocupando a janela inteira (sem o editor por trás):
- **Projetos:** lista com busca, data de modificação, aviso de pasta não encontrada e X para tirar da lista.
- **Novo projeto:** cartões dos 8 modelos (Vazio, Plataforma 3D, Carro e terreno, Personagem, Corrida realista, Mundo aberto, Física, Materiais e luz), nome, local e Criar. Dois cliques no cartão também criam.
- **Aprender:** o tutorial "Seu primeiro jogo" e os guias de cada parte da engine (os arquivos de `docs/`), lidos numa janela do próprio editor, com índice, imagens e links entre guias. *Ajuda → Guias e tutoriais* abre a mesma janela; `Vertex_Editor --tutorial` já abre no tutorial.
- **Abrir pasta...** e, com um projeto aberto, **Voltar ao editor** (ou Esc).

**Arquivo → Projetos** abre a mesma tela.

## Arquivos: versão, conversão e salvamento automático

Todo arquivo salvo (cena, prefab, material, projeto, tela de UI, blocos, game.vgame, save) começa com `"format"`, `"version"` e `"engine"`. Ao abrir um arquivo antigo, a engine converte sozinha, passo a passo, e avisa no Console. Um arquivo de uma engine mais nova abre com aviso. Ao salvar por cima de um arquivo de outra versão, o original fica guardado como `<arquivo>.v<N>.bak`.

A cada 3 minutos (Preferências), a cena com alterações ganha uma cópia em `.vertex/autosave/`. Se o editor cair, ao abrir o projeto aparece **Recuperar trabalho não salvo**. Detalhes em [docs/Arquivos.md](docs/Arquivos.md).

## Instalador e pacotes

`cd build && cpack -C Release` gera o `.deb` e o `.tar.gz` no Linux, e o instalador (NSIS) e o `.zip` no Windows. Instalada, a engine grava preferências na pasta do usuário, nunca na pasta de instalação. `.github/workflows/build.yml` compila, testa e empacota nos dois sistemas a cada push. Veja [docs/Pacotes.md](docs/Pacotes.md).

**Android:** `Tools/android/setup_android.sh` (Linux) e `setup_android.ps1` (Windows) instalam e configuram Java, Android SDK, NDK e CMake, e geram um APK de teste com Java + C++ (arm64-v8a). O job `android-teste` do GitHub Actions faz o mesmo sem PC. Veja [docs/Android.md](docs/Android.md).

## Prefabs ligados

Cópias de um `.vprefab` ficam ligadas ao arquivo:
- **Dois cliques no prefab** editam ele sozinho (modo prefab). Ao voltar, todas as cópias mudam.
- O que cada cópia muda vira **override** e é preservado.
- A barra no Inspetor tem **Abrir**, **Aplicar**, **Reverter** e **Desligar**.

Detalhes: `docs/Prefabs.md`.

## Editor de UI (menus e HUD sem programar)

Telas `.vui` com texto, botão, imagem, painel e barra, montadas arrastando numa prévia igual à do jogo:
- **Âncoras** seguram cada elemento no canto certo em qualquer resolução.
- Textos mostram valores do jogo (`Pontos: {pontos}`, `{Jogador.vida}`).
- Botões fazem ações sem código (carregar cena, abrir/fechar tela, sair) ou avisam o Lua (`UI.Clicked`).

Arraste a tela para a cena para ela aparecer no jogo. Detalhes: `docs/TelasUI.md`.

## Script Visual (blocos ligados por fios)

Eventos, ações e valores ligados por fios num `.vgraph`, que a Vertex traduz para Lua. Roda no Play, no jogo exportado e recarrega ao salvar:
- Mais de 50 blocos: Ao tocar, Se, Esperar, Mover, Tocar som, Carregar cena, Causar dano, Mandar ação para mecânicas...
- Erros aparecem na hora, e **Ver Lua** mostra o código gerado.

Detalhes: `docs/ScriptVisual.md`.

## Perfilador

**Janela → Perfilador** mostra o tempo de cada parte (física, scripts, animações, partículas, telas de UI, render, editor) por frame:
- gráfico dos últimos frames;
- picos e dica para a parte mais pesada;
- contadores (objetos, draw calls) e memória do programa e do Lua.

Detalhes: `docs/Perfilador.md`.

## Exportar o jogo (distribuir para outras pessoas)

1. **Arquivo → Configurações do jogo...**: nome, versão, cena inicial, tamanho da janela, tela cheia, VSync e ícone (arraste um PNG do Assets).
2. **Arquivo → Exportar jogo...** (Ctrl+B): escolha a pasta e clique em **Exportar**. O padrão é `Build/<NomeDoJogo>` dentro do projeto.

Sai uma pasta pronta, que roda em qualquer PC com Windows sem Visual Studio e sem instalar nada:

```
Build/Meu_Jogo/
  Meu_Jogo.exe        o Vertex_Player renomeado (engine sem editor e sem demo), com o ícone do jogo
  SDL3.dll  SDL3_image.dll
  game.vgame          nome, cena inicial, janela, tela cheia, ícone
  Assets/ Scenes/ Shaders/   só o que o jogo usa (ou tudo em Data.vpak)
Build/Meu_Jogo_instalador.iss   script do instalador
```

- **Só os assets usados**: entram todas as cenas, prefabs e scripts do projeto e tudo o que eles citam (modelos com seus `.mtl`/`.bin`/texturas, imagens, sons). Arquivos que ninguém cita ficam de fora. Um arquivo citado que só existe na engine (os sons e a fonte de exemplo) vem de lá. Citações a arquivos que não existem aparecem como aviso.
- **Juntar num só (Data.vpak)**: em vez das pastas soltas, um arquivo. Na primeira vez que o jogo abre, ele é extraído para a pasta de dados do usuário (`%APPDATA%\VertexGames\<jogo>`); nas outras vezes abre direto.
- **Sem Visual C++ Redistributable**: no Windows a runtime do C++ vai embutida nos executáveis (opção `VERTEX_STATIC_MSVC_RUNTIME`, ligada por padrão).
- **Ícone**: vai na janela do jogo em todos os sistemas e, no Windows, também no arquivo `.exe`.
- **Instalador**: instale o [Inno Setup](https://jrsoftware.org/isinfo.php) (gratuito), abra o `.iss` gerado e clique em *Build → Compile*. Sai um `Instalar_Meu_Jogo.exe` em português, com atalho no menu Iniciar, opção de atalho na área de trabalho e desinstalador.
- **Linux**: a mesma exportação funciona (o executável acha o `libSDL3.so` na própria pasta).
- **Linha de comando** (para automatizar): `Vertex_Editor <projeto> --export <pasta> [--pack]`.

No jogo exportado não há câmera livre, textos da demo nem F1/F3/F5/F9. O Esc é do jogo, não fecha a janela; para sair, feche a janela ou chame `Game.Quit()` num script, como o botão *Sair* do `Menu.lua`.

## Scripts Lua

A lógica do jogo fica em arquivos `.lua`, um por objeto. Manual completo: **`docs/ScriptsLua.md`**.

```lua
local Moeda = { props = { giro = 120 } }      -- props = variáveis do inspetor

function Moeda:Update(dt)
    self.object:Rotate(Vec3(0, self.giro * dt, 0))
end

function Moeda:OnCollisionEnter(outro)
    if outro.name == "Jogador" then
        Game.data.moedas = (Game.data.moedas or 0) + 1
        Audio.Play("Assets/Sounds/coin.wav")
        self.object:Destroy()
    end
end

return Moeda
```

A API cobre transform, física (velocidade, impulso, `grounded`, raycast, esfera de alcance), teclado, mouse e controle (`Input.GetAxis("Horizontal")` junta WASD, setas e analógico), áudio, textos e botões na tela (`UI.Text`, `UI.Button`), criar/achar/destruir objetos e prefabs, trocar de cena e dados que passam de uma cena para outra (`Game.data`).

**Exemplos** em `Assets/Scripts`: jogador de plataforma, câmera em 3ª pessoa, inimigo que persegue, moeda, porta, chegada e menu. As cenas `Assets/Scenes/menu.vscene` e `plataforma.vscene` juntam todos num joguinho: no `Vertex_Engine` aperte **4** (menu) ou **3** (fase); no editor, abra a cena e dê Play. Projetos novos do editor já vêm com esses scripts.

Bibliotecas: **Lua 5.4.8** (`External/lua-5.4.8`, compilada como C) e **sol2 3.3.0** (`External/sol2`, ponte com o C++). O sol2 ainda não suporta a Lua 5.5.

## Controles

| Ação | Tecla |
|---|---|
| Olhar | segurar botão **direito** do mouse e mover |
| Mover | W A S D |
| Subir / descer | E / Q (ou Espaço / Ctrl) |
| Mais rápido | Shift |
| Velocidade da câmera | rodinha do mouse |
| Arremessar bola (demo) | F |
| Empurrar objeto (demo) | clique esquerdo |
| Salvar / carregar a cena (rápido) | F5 / F9 |
| Trocar para a cena demo / arena | 1 / 2 |
| Criar um caixote (prefab) | P |
| Ferramentas de depuração | F1 |
| Mostrar colisores | F3 |
| Pausar/continuar música (demo) | M |
| Esconder/mostrar textos (demo) | H |
| Tela cheia | F11 |
| Screenshot | F12 |
| Sair | Esc |

Com controle: analógico esquerdo move, direito olha, LB/RB descem/sobem, gatilho direito acelera, botão A (Xbox) / X (PlayStation) arremessa bola.

Linha de comando: `--scene Assets/Scenes/arena.vscene` (abre outra cena), `--tools` (abre com as ferramentas), `--width 1600 --height 900`, `--novsync`, `--model caminho/arquivo` (visualiza um modelo `.obj`, `.gltf` ou `.glb` no centro da cena), `--colliders` (já abre mostrando os colisores), `--noaudio` (sem som), `--frames 120 --screenshot saida.png` (renderiza 120 frames, salva a imagem e fecha), `--vulkan` / `--gl` / `--gles` (força o backend gráfico; sem isso, Vulkan se a placa tiver, senão OpenGL; `--gles` é o OpenGL ES 3.0 do celular).

## Cenas e prefabs em arquivo

As fases agora são **arquivos** em `Assets/Scenes/` (formato JSON, abre no Bloco de Notas). A engine abre `demo.vscene` ao iniciar; `arena.vscene` é uma segunda cena, escrita à mão, para mostrar o formato.

```cpp
SaveScene("Assets/Scenes/fase1.vscene");      // salva tudo: objetos, câmera, sol, ambiente
LoadScene("Assets/Scenes/fase1.vscene");      // abre (fora de callbacks)
ChangeScene("Assets/Scenes/fase2.vscene");    // troca no próximo frame; pode chamar de qualquer lugar

Vertex::GameObject* caixa = SpawnPrefab("Assets/Prefabs/crate.vprefab"); // cria uma cópia
SavePrefab(*inimigo, "Assets/Prefabs/inimigo.vprefab");                  // objeto + filhos
```

Pelo F1 também dá: seção **Cena** (salvar, abrir, recarregar, trocar) e, no inspetor, **Salvar como prefab**.

**O que vai para o arquivo:** nome, posição, rotação (em graus), escala, hierarquia, malha (primitiva ou parte de um modelo), material e textura, colisor e corpo físico, objetos inativos, comportamentos e propriedades.

**Malhas:** use `SetPrimitive(...)` ou `SpawnModel(...)`, que lembram de onde a malha veio:

```cpp
chao.SetPrimitive(Vertex::MeshSource::Plane(24.0f));
bola.SetPrimitive(Vertex::MeshSource::Sphere(48, 24));
caixa.SetPrimitive(Vertex::MeshSource::Cube());
```

Uma malha montada à mão no código (`SetMesh(Mesh)`) não vai para o arquivo; a engine avisa no console.

**Código não vai para o arquivo.** Por isso existem os **comportamentos**: funções C++ com nome, registradas uma vez. O arquivo guarda só o nome e os valores (propriedades), e ao abrir a cena a função é ligada de novo:

```cpp
// Registrar ANTES de carregar cenas (ex.: em Engine::RegisterDemoBehaviors)
RegisterBehavior("Girar", [](Vertex::GameObject& objeto)
{
    objeto.SetUpdateCallback([](Vertex::GameObject& self, float dt)
    {
        const float velocidade = self.GetFloat("velocidade", 1.0f); // 1 = padrão
        self.GetTransform().Rotate(Vertex::Vector3(0.0f, velocidade * dt, 0.0f));
    });
});

moinho.SetProperty("velocidade", 2.5f);
scene.AddBehavior(moinho, "Girar");
```

No arquivo isso aparece como `"behaviors": ["Girar"]` e `"properties": { "velocidade": 2.5 }`, e as propriedades podem ser editadas ao vivo no F1. A demo traz três prontos: `ImpactSound` (som ao bater), `Orbiter` (dá voltas) e `TriggerFeedback` (gatilho que pisca e mostra mensagem). Na fase 4 do roteiro, scripts em Lua vão ocupar esse papel.

**Onde o arquivo é gravado:** salvar um caminho relativo (`Assets/...`) grava junto do executável **e** na pasta `Assets/` do projeto, ao lado do `CMakeLists.txt`. Sem isso, a cena salva seria apagada no próximo build, que copia `Assets/` por cima. O salvamento rápido (F5) fica só junto do executável (`quicksave.vscene`).

**Arquivo com erro** não derruba nada: se não for JSON válido, a cena atual continua aberta; um campo com valor errado só gera um aviso no console e usa o padrão.

## Criando a sua cena

Há dois jeitos: editar/criar um arquivo `.vscene` (veja acima) ou montar em C++. A cena de exemplo em código fica em `Engine::CreateDemoScene()` (`Engine/Core/Engine.cpp`); `--export-demo arquivo.vscene` salva o que ela monta num arquivo (foi assim que `demo.vscene` foi gerada).

```cpp
// Objeto com malha, textura e material
Vertex::GameObject& caixa = scene.CreateGameObject("Caixa");
caixa.SetPrimitive(Vertex::MeshSource::Cube());
caixa.GetTransform().SetPosition(Vertex::Vector3(2.0f, 1.0f, 0.0f));
caixa.GetMaterial().SetTexture(LoadTexture("Assets/Textures/madeira.png"));
caixa.GetMaterial().SetRoughness(0.7f);

// Comportamento: roda todo frame
caixa.SetUpdateCallback([](Vertex::GameObject& self, float dt)
{
    self.GetTransform().Rotate(Vertex::Vector3(0.0f, dt, 0.0f));
});

// Achar e remover objetos
if (Vertex::GameObject* obj = scene.FindGameObject("Caixa"))
{
    scene.DestroyGameObject(obj);
}
```

## Controle (gamepad)

```cpp
if (input.IsGamepadConnected())
{
    float x = input.GetGamepadLeftX();   // -1 (esquerda) a +1 (direita)
    float y = input.GetGamepadLeftY();   // -1 (baixo) a +1 (cima)

    body.velocity.x = x * 4.0f;
    body.velocity.z = -y * 4.0f;

    if (body.grounded && input.WasGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH))
    {
        body.velocity.y = 6.0f;                 // pulo
        input.RumbleGamepad(0.3f, 0.3f, 100);   // vibra por 100 ms
    }
}
```

- Funciona com Xbox, PlayStation, Switch Pro e a maioria dos genéricos; pode conectar e desconectar com o jogo aberto. Usa o primeiro controle encontrado.
- Botões por **posição**: `SOUTH` = A (Xbox) / X (PS), `EAST` = B / bolinha, `WEST` = X / quadrado, `NORTH` = Y / triângulo. Também `LEFT_SHOULDER`, `RIGHT_SHOULDER`, `START`, `BACK`, `DPAD_UP`...
- Analógicos já vêm com zona morta (`SetGamepadDeadZone` ajusta). Gatilhos: `GetGamepadLeftTrigger()` / `RightTrigger()`, de 0 a 1.
- Dica: some teclado e controle para o jogo aceitar os dois ao mesmo tempo.

## Ferramentas de depuração (Dear ImGui)

**F1** abre duas janelas: uma com FPS, luz, gravidade, volume e opções de exibição; outra com a lista de objetos da cena, onde dá para editar ao vivo posição, rotação, escala, cor, material e física de cada um, ou destruí-lo.

As janelas são **encaixáveis** (Dear ImGui, branch *docking*): arraste uma janela pela barra de título até a borda da tela ou até outra janela para prendê-la ou juntá-las em abas. A arrumação fica salva em `imgui_layout.ini`, ao lado do executável (apague o arquivo para voltar ao padrão).

**Gizmo (ImGuizmo):** ao clicar num objeto da lista aparecem setas sobre ele na cena. Arraste uma seta para mover. Com as ferramentas abertas: **G** = mover, **R** = girar, **T** = escalar. "Eixos do objeto" alinha as setas ao objeto; "Encaixe" anda em passos de 0,5 m, 15° e 0,1.

Para criar a sua janela, escreva dentro de `Engine::DrawDebugPanels()`:

```cpp
ImGui::Begin("Meu jogo");
ImGui::Text("Pontos: %d", pontos);
ImGui::SliderFloat("Velocidade do jogador", &velocidade, 0.0f, 20.0f);
if (ImGui::Button("Reiniciar fase")) { ReiniciarFase(); }
ImGui::End();
```

Enquanto o mouse ou o teclado está numa janela de ferramentas, o jogo ignora cliques e teclas. ImGui é para **ferramentas**; a interface do jogador (placar, menus) continua no `UIRenderer`. "Demo do ImGui" na janela principal mostra tudo que a biblioteca sabe fazer.

## Configurações salvas (JSON)

Ao fechar, a engine grava `vertex_settings.json` na pasta do executável (tamanho da janela, VSync, volumes, opções de depuração) e lê de volta ao abrir. Pode editar no Bloco de Notas; arquivo ausente ou corrompido só faz voltar aos padrões. Para guardar um valor novo, adicione o campo em `Core/Settings.h` e uma linha em `Load()` e `Save()`.

A biblioteca nlohmann/json fica disponível para os seus próprios arquivos (fases, save game):

```cpp
#include <json.hpp>

nlohmann::json save;
save["fase"] = 3;
save["jogador"]["vida"] = 80;
std::ofstream("save.json") << save.dump(4);
```

## ECS (EnTT)

A cena tem um *registry* do EnTT para os **dados do seu jogo** (vida, pontos, inventário, IA):

```cpp
#include <entt/entt.hpp>

struct Vida  { int pontos = 100; };
struct Dono  { std::uint64_t objeto; };   // GameObject::GetId()

entt::registry& reg = scene.GetRegistry();

entt::entity inimigo = reg.create();
reg.emplace<Vida>(inimigo, 50);
reg.emplace<Dono>(inimigo, objetoDoInimigo.GetId());

// Todos que têm Vida:
for (auto [entidade, vida] : reg.view<Vida>().each())
{
    if (vida.pontos <= 0) { /* ... */ }
}
```

Os `GameObject` (malha, transform, física) continuam sendo a base da engine; o registry é um complemento. Migrar a engine inteira para ECS seria uma reescrita grande, que só vale a pena se um jogo seu precisar de milhares de objetos.

## Áudio

```cpp
audio.Play("Assets/Sounds/coin.wav");                          // efeito
audio.Play("Assets/Sounds/coin.wav", 0.5f, 1.5f);              // volume 50%, mais agudo
audio.PlayAt("Assets/Sounds/bounce.wav", objeto.GetWorldPosition()); // som 3D
audio.PlayMusic("Assets/Sounds/music.wav", 0.4f);              // música em loop
audio.SetMusicPaused(true);
audio.SetMasterVolume(0.8f);
```

- Formatos: **WAV, MP3 e FLAC**. **OGG** também: o `stb_vorbis.c` (v1.24, domínio público, github.com/nothings/stb) está em `External/stb` e o CMake avisa "audio OGG ligado". Sem esse arquivo o projeto ainda compila, só sem OGG. Exemplo: `Assets/Sounds/music.ogg` (a mesma música do `music.wav`, 17 KB em vez de 350 KB), tocada pelo `DirigirCarro.lua`.
- Volumes separados para a tela de opções: `audio.SetMusicChannelVolume(0.6f)` e `audio.SetEffectsVolume(0.8f)` (além do geral, `SetMasterVolume`).
- Som 3D fica mais baixo com a distância e sai do lado em que o objeto está; o "ouvinte" é a câmera.
- Efeitos ficam na memória depois do primeiro uso (`audio.Preload(...)` carrega antes). Música é lida aos poucos, pode ser um arquivo grande.
- Sem placa de som, tudo funciona em silêncio, sem erro.
- Uso típico: tocar dentro de `SetOnCollisionEnter` (batida, moeda) ou ao apertar uma tecla (tiro, pulo).
- Fora do `Engine`, use `engine.GetAudio()`.

## Texto e interface (placar, menus)

```cpp
Vertex::Font* fonte = LoadFont("Assets/Fonts/DejaVuSans.ttf", 24.0f); // uma vez, ao criar a cena

// TODO frame (ex.: em DrawDemoHud ou num SetUpdateCallback):
ui.Rect(10, 10, 220, 44, Vertex::Color(0, 0, 0, 0.5f));               // fundo semitransparente
ui.Text(*fonte, "Pontos: " + std::to_string(pontos), 22, 18);
ui.TextCentered(*fonte, "FIM DE JOGO", larguraDaTela * 0.5f, 200, Vertex::Color(1, 0.3f, 0.3f));
ui.TextShadowed(*fonte, "Vida: 3", 22, 60);                           // com sombra
```

- Coordenadas em **pixels**, com (0, 0) no canto de cima-esquerda.
- É "modo imediato": o que você não desenhar neste frame, some. Não há botões prontos ainda; um botão é um `Rect` + `Text` + checar se o mouse (`input.GetMouseX/Y`) está dentro ao clicar.
- Acentos funcionam (texto em UTF-8). Emojis e alfabetos não latinos viram `?`.
- `fonte->MeasureWidth(texto)` dá a largura, para alinhar.
- `Assets/Fonts/` traz a DejaVu Sans (normal e negrito), de uso livre. Qualquer `.ttf` serve.

## Usando modelos 3D (.obj, .gltf, .glb)

Coloque o `.obj`, o `.mtl` e as texturas dentro de `Assets/` e chame:

```cpp
if (Vertex::GameObject* casa = SpawnModel("Assets/Models/house.obj", "Casa"))
{
    casa->GetTransform().SetPosition(Vertex::Vector3(4.0f, 0.0f, -2.0f));
    casa->GetTransform().SetRotation(Vertex::Vector3(0.0f, Vertex::Radians(30.0f), 0.0f));
}
```

- Cores, brilho e textura vêm do `.mtl` automaticamente.
- Modelo com vários materiais vira um objeto principal com um filho por material; mova sempre o principal.
- Chamar `SpawnModel` de novo com o mesmo arquivo cria outra cópia sem ler o disco de novo.
- `LoadModel(caminho)` devolve os dados (tamanho, centro, nº de triângulos) sem criar objeto.
- Para testar um arquivo rápido: `Vertex_Engine --model Assets/Models/torus.obj`.
- Arquivo sem normais: são calculadas (suaves; `s off` no arquivo deixa as faces retas).

Exportando do Blender: *File → Export → Wavefront (.obj)*, Forward = **-Z**, Up = **Y**, com *UV Coordinates*, *Normals* e *Materials* marcados. Copie também as imagens das texturas.

**glTF / GLB** funciona igual, com o mesmo `SpawnModel`:

```cpp
SpawnModel("Assets/Models/robot.glb", "Robo");
```

- `.glb` é um arquivo só (malhas + texturas dentro); `.gltf` vem com um `.bin` e imagens ao lado, que precisam ser copiados juntos.
- Lê a hierarquia de peças, materiais PBR (cor, metallic, roughness, textura de cor) e cores por vértice.
- **Esqueleto e animações:** lê o primeiro esqueleto do arquivo (até 100 ossos) e todas as animações dele. O objeto principal ganha um animador que toca sozinho a primeira animação (ou a escolhida). Peças comuns presas a um osso (uma espada na mão) acompanham esse osso. Ainda não lê animação de objetos sem esqueleto, *morph targets*, normal maps, transparência nem compressão Draco.
- No Blender: *File → Export → glTF 2.0*, formato *glTF Binary (.glb)*, com *Animation* marcado. Cada *Action* vira uma animação com o mesmo nome.

```cpp
Vertex::GameObject* heroi = SpawnModel("Assets/Models/boneco.glb", "Heroi");
heroi->GetAnimator().Play("Walk");        // troca suave (0,25 s)
heroi->GetAnimator().Play("Jump", 0.1f);  // troca mais rápida
heroi->GetAnimator().speed = 1.5f;
```

`Assets/Models/boneco.glb` é um boneco de teste (7 ossos, animações *Idle*, *Walk* e *Jump*). O formato OBJ não tem animação; para personagens animados use glTF. `Assets/Models/aventureiro.glb` tem esqueleto humano completo (17 ossos) e *Idle*, *Walk*, *Run*, *Jump*, *Fall* e *Land*, para o Movimento (gerado por `tools/gerar_aventureiro.py`).

Hierarquia (qualquer objeto, não só modelos):

```cpp
arma.SetParent(&jogador);   // a arma passa a acompanhar o jogador
arma.GetTransform().SetPosition(Vertex::Vector3(0.4f, 0.0f, -0.6f)); // posição RELATIVA ao pai
```

## Visual: céu, luzes, materiais, transparência, pós-processamento e partículas

A imagem é feita em HDR (luz sem limite) e o pós-processamento cuida do resto: bloom (o que passa de 1 "vaza" luz), exposição, tonemap ACES, correção de cor, vinheta e FXAA. Tudo vai para o `.vscene` (em `environment`) e se ajusta no inspetor da cena.

```cpp
scene.GetSky().mode = Vertex::SkyMode::Gradient;      // ou Texture (foto 360, 2:1) ou Color
scene.GetSky().texturePath = "Assets/Textures/ceu_tarde.png";
scene.GetFog().enabled = true;  scene.GetFog().start = 15;  scene.GetFog().end = 90;
scene.GetPostProcess().bloomIntensity = 0.6f;
scene.GetPostProcess().vignette = 0.3f;
```

- **Céu:** *Cor* (o fundo de sempre, aparece exatamente com a cor escolhida), *Gradiente* (topo, horizonte, chão e o disco do sol na direção do sol) ou *Foto 360* (imagem equiretangular). Com *Reflexos do céu*, metais e superfícies lisas refletem o céu de verdade.
- **Luzes com sombra:** `light.castShadows = true`. Até 4 spots e 2 lâmpadas com sombra ao mesmo tempo (as mais perto da câmera entre as 8 luzes ativas). Lâmpadas usam um mapa em cubo (6 direções), então custam mais.
- **Material** (`material.GetSurface()`): `normalMap` (relevo, padrão OpenGL/glTF; não precisa de tangentes no modelo), `metalRoughMap` (verde = aspereza, azul = metal), `emissionColor`/`emissionStrength`/`emissionMap` (brilho próprio; acima de 1 brilha com o bloom), `tilingU`/`tilingV` (repetir a textura), `alphaMode` = `Opaque`, `Cutout` (folhas, grades: some onde o alpha da textura é menor que `alphaCutoff`) ou `Blend` (vidro, água: `opacity`), e `doubleSided`. Modelos glTF e OBJ (`map_Bump`, `Ke`, `map_Ke`, `d`) já trazem isso.
- **Transparência:** os translúcidos são desenhados depois dos sólidos, de trás para frente. Vidro muito transparente (opacidade < 0,5) não faz sombra; o recorte faz sombra com os buracos.
- **Partículas:**

```cpp
Vertex::ParticleEmitter& fogo = objeto.AddParticles(Vertex::ParticleEmitter::Preset("fogo"));
fogo.settings.rate = 80;             // por segundo
fogo.settings.brightness = 4;        // brilha com o bloom
fogo.Emit(30);                       // rajada agora
```

Prontos: `fogo`, `fumaca`, `faiscas`, `chuva`, `explosao` (rajada única) e `magia`. Cada emissor tem quantidade por segundo, rajada, máximo, vida, velocidade, direção e abertura do cone, gravidade, freio do ar, tamanho/cor/opacidade do começo ao fim, brilho, giro, "esticar" na direção do movimento (chuva, faíscas), mistura *soma luz* ou *cobre*, textura própria (padrão: bolinha suave) e se ficam no mundo ou andam com o objeto. São simuladas na CPU (até 20 mil por emissor).

## Terreno, juntas, veículos, telas do jogo, save e tela de carregamento

**Terreno** (grade de alturas; a malha e o colisor de malha são gerados sozinhos e as alturas vão para o `.vscene`):

```cpp
Vertex::Terrain& t = chao.AddTerrain(129, 64.0f, 8.0f); // pontos por lado, tamanho (m), altura máxima (m)
t.GenerateHills(42, 0.5f);                               // ou FromImage(...), Flatten(0.2f)

Vertex::Terrain::BrushSettings b;                        // pincel: raio, força, borda, quadrado, máscara...
b.radius = 6.0f; b.strength = 5.0f; b.falloff = 0.6f;
t.ApplyBrush(Vertex::Terrain::Brush::Raise, x, z, b, dt);     // Lower, Smooth, Flatten, Noise, Terrace, Erode, Hole
t.ApplyRamp({ -20, 1, 0 }, { 20, 6, 0 }, 4.0f);               // rampa reta (x, altura, z locais), 4 m de largura

t.AddLayer("Assets/Textures/grama.png", 6.0f);           // camadas pintadas (até 8)
t.AddLayer("Assets/Textures/pedra.png", 5.0f);
b.paintLayer = 1; t.ApplyBrush(Vertex::Terrain::Brush::Paint, x, z, b, dt);
Vertex::Terrain::AutoPaintRules r; r.slopeLayer = 1; r.slopeDegrees = 30; t.AutoPaint(r);
t.layers[1].normalMap = "Assets/Textures/pedra_normal.png";  // relevo da camada (carregue normalRef pelo AssetProvider)
t.heightBlend = 0.6f; t.antiTiling = true;

int pinheiro = t.AddFoliageType(Vertex::Terrain::FoliageShape::Pine);  // Grass, Flower, Bush, Tree, Rock, Model
t.foliageTypes[pinheiro].density = 0.02f;                // por m²
t.PaintFoliage(pinheiro, x, z, 8.0f, 1.0f, seed);        // pincel (raio 8 m)
t.FillFoliage(pinheiro, 0, seed);                        // terreno todo, só na camada 0 (-1 = todas)

Vertex::GameObject& lago = scene.CreateGameObject("Lago");
lago.AddWater(60.0f).clarity = 3.0f;                     // lado (m); cores, ondas, reflexo, espuma...
lago.GetTransform().SetPosition({ 0, 1.5f, 0 });         // a altura da água

chao.RebuildTerrainMesh();                               // malha e colisor (a pintura não precisa)
float y; chao.GetTerrainHeight(x, z, y);                 // altura no mundo
int camada = chao.GetTerrainLayerAt(x, z);               // 0 a 7, ou -1
```

As camadas vão para o `.vscene` (pesos por ponto em base64: 4 canais com até 4 camadas, assim versões antigas ainda abrem; 8 com mais) junto com os buracos, a folhagem (13 bytes por planta) e a água. O renderer junta as texturas das camadas em duas pilhas (`GL_TEXTURE_2D_ARRAY`, cor e relevo) e o shader mistura até 8. As texturas `terra.png`, `pedra.png`, `areia.png`, `neve.png`, `cascalho.png` e os relevos `pedra_normal.png`, `terra_normal.png`, `cascalho_normal.png` (gerados por `tools/gen_texturas_terreno.py`) vêm com a engine. Todas as texturas com mipmap agora usam filtro anisotrópico (até 8x) quando a placa tem: o chão visto de lado fica mais nítido.

**Juntas** (Jolt): `JointSettings j; j.type = JointType::Hinge; j.target = "Batente"; j.anchor = {-0.5f, 0, 0}; porta.SetJoint(j);`. Tipos: `Fixed`, `Hinge` (com limites e motor), `Point`, `Distance` (corda: pode afrouxar), `Spring` (mola: frequência e amortecimento), `Slider` (trilho). Sem `target` a junta prende no mundo.

**Veículo** (o carro da Jolt: motor, câmbio automático, diferencial, suspensão e atrito dos pneus): uma caixa Dynamic com `SetVehicle(VehicleSettings{...})`; o script controla `throttle`, `steering`, `brake` e `handBrake`, e lê `speed`, `rpm` e `gear`. Os nomes em `wheelObjects` (4 objetos, de preferência cilindros sem colisor) acompanham as rodas. Novo também o primitivo **cilindro** (`MeshSource::Cylinder()`).

**Sombras em cascata:** `scene.GetShadows().cascades = true; scene.GetShadows().distance = 100;` divide a sombra do sol em 3 faixas que seguem a câmera (perto nítida, longe mais grossa). Projetos novos já vêm assim; cenas antigas continuam com a área fixa.

**Interface do jogador:** `Vertex::UIWidgets` (no Lua, `UI.Button/Toggle/Slider/Select/Panel`) com foco para teclado e controle. **Pausa:** `scripts.SetTimeScale(0)` (Lua `Game.SetPaused(true)`); o `Engine` multiplica o `dt` da cena por isso. **Save:** API `Save.*` no Lua (JSON em `.vsave`). **Tela de carregamento:** `ScenePreloader` lê modelos e imagens numa thread enquanto mostra "Carregando..." com a barra; no fim só falta enviar as texturas para a GPU. Vale para toda troca de cena no `Engine` e no jogo exportado.

## Física e colisão

Todo objeto pode ter um **colisor** (a forma invisível que detecta toques) e um **tipo de corpo**:

| Tipo | Quem move | Para quê |
|---|---|---|
| `Static` (padrão) | ninguém | chão, paredes, cenário |
| `Dynamic` | a física | caixas, bolas, personagem |
| `Kinematic` | o seu código | plataformas móveis, portas |
| `Character` | o seu código diz a velocidade, a engine resolve | o personagem do jogador: sobe degraus e rampas, não tomba |

```cpp
// Chão: caixa parada
chao.SetBoxCollider(Vertex::Vector3(12.0f, 0.5f, 12.0f), Vertex::Vector3(0.0f, -0.5f, 0.0f));

// Bola que cai e quica
bola.SetSphereCollider(1.0f);
bola.SetBodyType(Vertex::BodyType::Dynamic);
bola.GetBody().restitution = 0.6f;

// Colisor do tamanho exato da malha
caixote.FitBoxColliderToMesh();
caixote.SetBodyType(Vertex::BodyType::Dynamic);

// Outras formas
barril.SetCylinderCollider(0.4f, 0.6f);   // raio, meia altura
pilula.SetCapsuleCollider(0.3f, 0.5f);    // raio, meia altura da parte reta
cenario.SetMeshCollider();                // os triângulos da própria malha
```

O colisor de **malha** é exato e ideal para cenário parado; num corpo que se move ele vira o "casco" convexo da malha (a Jolt não simula malhas côncavas em movimento).

**Controlador de personagem** (o jeito recomendado para o jogador):

```cpp
player.SetCapsuleCollider(0.3f, 0.5f);             // 1,6 m de altura
player.SetBodyType(Vertex::BodyType::Character);
player.GetBody().stepHeight = 0.35f;               // sobe degraus até 35 cm
player.GetBody().maxSlope = 50.0f;                 // e rampas até 50 graus

player.SetUpdateCallback([this](Vertex::GameObject& self, float)
{
    Vertex::RigidBody& body = self.GetBody();
    body.velocity.x = /* entrada */ 0.0f;          // anda: você manda a velocidade
    body.velocity.z = 0.0f;
    if (body.grounded && input.WasKeyPressed(SDL_SCANCODE_SPACE)) body.velocity.y = 6.0f;
});
```

A gravidade, o "grudar" no chão ao descer, degraus, rampas, plataformas móveis e empurrar caixas ficam com a engine (usa o `CharacterVirtual` da Jolt). Gatilhos e `SetOnCollisionEnter` funcionam igual. Na física simples (`VERTEX_USE_JOLT=OFF`) o Character vira um Dynamic que não gira: anda, pula e cai, mas não sobe degraus sozinho.

O personagem `Dynamic` com *Travar rotação*, abaixo, continua funcionando (é o do exemplo de plataforma):

**Personagem que anda e pula** (dentro do `SetUpdateCallback`):

```cpp
player.SetBoxCollider(Vertex::Vector3(0.4f, 0.9f, 0.4f));
player.SetBodyType(Vertex::BodyType::Dynamic);
player.GetBody().freezeRotation = true; // senão o personagem tomba como uma caixa
player.GetBody().friction = 0.0f;       // senão ele "gruda" ao encostar em paredes

player.SetUpdateCallback([this](Vertex::GameObject& self, float)
{
    Vertex::RigidBody& body = self.GetBody();

    body.velocity.x = 0.0f;
    body.velocity.z = 0.0f;
    if (input.IsKeyDown(SDL_SCANCODE_LEFT))  body.velocity.x = -4.0f;
    if (input.IsKeyDown(SDL_SCANCODE_RIGHT)) body.velocity.x =  4.0f;
    if (input.IsKeyDown(SDL_SCANCODE_UP))    body.velocity.z = -4.0f;
    if (input.IsKeyDown(SDL_SCANCODE_DOWN))  body.velocity.z =  4.0f;

    // grounded = está apoiado em algo; sem isso daria para pular no ar
    if (body.grounded && input.WasKeyPressed(SDL_SCANCODE_SPACE))
    {
        body.velocity.y = 6.0f;
    }
});
```

Mexa na **velocidade** (`GetBody().velocity`), não na posição: assim a física impede atravessar paredes.

**Gatilhos e eventos** (moedas, checkpoints, dano):

```cpp
moeda.SetSphereCollider(0.5f);
moeda.SetTrigger(true); // detecta, mas não bloqueia

moeda.SetOnCollisionEnter([this](Vertex::GameObject& self, Vertex::GameObject& other)
{
    if (std::string(other.GetName()) == "Player")
    {
        scene.DestroyGameObject(&self); // seguro dentro de callbacks
    }
});
```

`SetOnCollisionEnter` / `SetOnCollisionExit` também funcionam para colisões normais (ex.: tocar som ao bater).

**Raycast** (tiro, mira, clicar em objetos, "tem chão à frente?"):

```cpp
Vertex::RaycastHit hit;
const Vertex::Camera& cam = scene.GetCamera();

if (scene.Raycast(cam.GetPosition(), cam.GetRayDirection(0.0f, 0.0f), 100.0f, hit))
{
    // hit.object, hit.point, hit.normal, hit.distance
    hit.object->AddImpulse(Vertex::Vector3(0.0f, 5.0f, 0.0f));
}
```

Outros: `scene.OverlapSphere(centro, raio)` (quem está na área de uma explosão), `scene.GetPhysics().SetGravity(...)`, e `mass`, `friction`, `gravityScale`, `linearDamping` no `GetBody()`.

Aperte **F3** para ver os colisores: verde = Static, laranja = Dynamic, azul = Kinematic, verde-claro = Character, amarelo = gatilho. Cápsula, cilindro e malha aparecem como a caixa que os envolve.

**Rotação, rampas e objetos tombando** (com a Jolt):

```cpp
// Rampa: uma caixa parada, inclinada
rampa.SetBoxCollider(Vertex::Vector3(4.0f, 0.25f, 2.0f));
rampa.GetTransform().SetRotation(Vertex::Vector3(0.0f, 0.0f, Vertex::Radians(25.0f)));

// Dar um giro num objeto
caixote.GetBody().angularVelocity = Vertex::Vector3(0.0f, 5.0f, 0.0f);
```

**Duas físicas, mesma forma de usar.** O padrão é a **Jolt Physics** (a mesma de jogos comerciais): os corpos giram, tombam e rolam, as caixas acompanham a rotação do objeto e objetos rápidos não atravessam paredes. Com `-DVERTEX_USE_JOLT=OFF` entra a física simples da engine (caixas sempre alinhadas aos eixos, nada gira), que compila muito mais rápido. O seu código de jogo é o mesmo nas duas.

**Limites atuais:**
- Na física simples, cápsula, cilindro e malha viram a caixa que os envolve.
- Corpos `Dynamic` devem ser objetos sem pai.
- `SetOnCollisionExit` não é chamado quando o outro objeto é destruído ou desativado enquanto ainda está encostado.
- Juntas e veículos só com a Jolt (a física simples avisa e ignora). Na física simples o terreno funciona pela altura (objetos param em cima dele) e os buracos do terreno não deixam cair (com a Jolt deixam). Troncos sólidos da folhagem só com a Jolt.
- Até 8192 corpos (constante `MaxBodies` em `PhysicsWorldJolt.cpp`).

## Testes automáticos

`Tests/PhysicsTests.cpp` roda 54 cenários sem abrir janela: hierarquia, física (queda e quique, pilha de caixas, atrito, pulo, gatilhos, raycast, massas, criar/destruir durante o frame, rampa e objetos tombando), carregadores de modelo, texto UTF-8, áudio, controle (com um controle virtual), configurações JSON, ECS, matemática do gizmo, peças do editor (desfazer, projetos, clique na cena), scripts Lua (Start/Update, variáveis do inspetor, colisão, erro com a linha, recarga, teclado) a exportação (game.vgame, Data.vpak, "só os assets usados" com .obj/.mtl/.gltf/.bin, scripts e prefabs) os colisores cápsula/cilindro/malha, o esqueleto e as animações do boneco (pose, troca suave, salvar/abrir o animador), o controlador de personagem (sobe dois degraus, sobe rampa de 30° mas não de 70°, pula, pega gatilho, empurra caixa), a cena `personagem.vscene` jogando (Idle → Walk → Jump → Idle), a parte visual (partículas: quantidade, rajada, limite, parar, espaço do mundo; materiais, luzes com sombra, céu, névoa e pós-processamento indo e voltando do arquivo; glTF e OBJ com normal map, brilho e transparência; partículas e névoa pelo Lua) o fim da fase 6 (terreno: alturas, pincel, malha igual à altura, bola parando em cima, arquivo; juntas: porta na dobradiça, pêndulo, motor, soltar; carro: assenta, acelera a 47 km/h, vira, freia e as rodas acompanham; cilindro; cascatas; carregamento em segundo plano; menus com teclado; save com Vec3 e tabelas; pausa e câmera lenta; fim de jogo e pausa da plataforma) o editor de cenário (borda dura e suave do pincel, quadrado girado, máscara de imagem, ruído, terraços em degraus de 1 m, erosão conservando a terra, rampa reta, buraco tirando triângulos e tapando, camadas pintando/apagando com pesos somando 255, tirar camada, pintura automática por altura e inclinação, tudo no arquivo e `Scene.TerrainLayer` no Lua), folhagem, água e 8 camadas (pintar a 8ª camada, arquivo com 4 ou 8 canais, relevo e mistura no arquivo; pincel de folhagem com a densidade certa, espaço mínimo, inclinação máxima, buraco, arrancar, preencher só numa camada, arquivo, tirar um tipo; tronco sólido parando o raio com a Jolt; água: malha, ondas, altura, arquivo e `Scene.WaterHeight`), a camada Vertex Editor (cores e paleta da marca, atalhos lidos/escritos, comandos com conflito e atalhos salvos, arranjos com nome, ferramentas ligando/desligando, avisos, validação dos campos, tipos do navegador, preferências novas e antigas, material `.vmat`, ordem dos objetos e objeto travado no clique), o Editor de Material (desfazer/refazer, salvo ou com mudanças, descartar, limite do desfazer, objetos ligados ao `.vmat` sincronizando cada um com seu shader, renomear e cenas antigas sem ligação), o Gameplay Composer (biblioteca de mecânicas com eventos, ações e parâmetros; porta trancada recusando, chave coletada, porta abrindo com a chave e gastando-a, conexão acendendo a lâmpada e dando item, área de gatilho, `Send`/`GetMechanic`/inventário pelo Lua, conexão para objeto inexistente e conexões em círculo, mecânica desligada, script e mecânica juntos, arquivo ida e volta), vida e dano (invulnerabilidade, times, cura, morte, reviver, regeneração, sumir ao morrer), percepção (cone, distância, parede no meio), navegação (parede contornada, degrau baixo sim e caixa alta não, raio do agente, corpo dinâmico ignorado, caminho esticado), agentes sem corpo e com corpo Character, e o Inimigo contornando a parede e atacando, com armadilha e eventos pelas conexões), navegação sobre terreno, e o Smart Setup (nomes de animação em inglês, português e Mixamo; análise do boneco; Personagem Jogável e Inimigo montados; câmera antiga reaproveitada; e jogando: W anda para onde a câmera olha, anima, pula, a câmera segue e o inimigo persegue e bate; Veículo achando as rodas pela forma ou pelo nome, pivôs sem mexer as rodas, andando para a frente e trocando de marcha; Porta girando na dobradiça e exigindo a chave; moeda coletada; inventário passando de cena, no save e zerado num jogo novo), os prefabs ligados (overrides preservados ao mudar o prefab, objetos acrescentados na cópia, reverter, aplicar sem levar o lugar da cópia, tirar algo do prefab, escala da raiz, desligar, arquivo), as telas de UI (âncoras em três resoluções, arrastar em qualquer âncora, clique, arquivo, `{valores}`, e no jogo: botão que avisa o Lua, carrega cena, fecha a tela, `UI.Show/Hide`), o perfilador (só mede ligado, seções, histórico, picos, memória), os scripts visuais (regras dos fios, tradução, laço sem fim recusado, bloco solto avisado, e rodando: Esperar, Repetir, Mover, A cada N segundos, tecla com Se/Comparar, Ao levar dano, recarga ao salvar), o jogo de corrida (`corrida.vscene` abre com terreno, pista, carro e rivais; contagem 3-2-1; o carro acelera em cima da pista e a IA percorre mais de 120 m seguindo a rota), o céu físico (sol pela hora, pôr do sol mais laranja, lua à noite, tempo passando da meia-noite), a luz do céu em harmônicos esféricos, o LOD (malha simplificada do mesmo tamanho), sondas/SSAO/impostores no arquivo e `Scene.SetTimeOfDay` no Lua, as Reações (quando a porta abre a luz acende, chegar perto, a cada N segundos, esperar, só uma vez, recarga no Play, arquivo, sugestões), a Linha do Tempo (curvas, quadros, alvos filhos, eventos, Terminou, repetir, Lua, Reações, arquivo), o Movimento suave (passos juntos e em sequência, esperar, chamar função, repetir, vai-e-volta, objeto destruído no meio, Lua, UI, câmera, tempo real com o jogo pausado, Reações, blocos e a mecânica Movimento contínuo), o Movimento (ossos humanos achados pelo nome e pela hierarquia, IK de duas juntas chegando ao alvo sem esticar os ossos, mistura andar/correr com os passos juntos, parado → andando → correndo → pulando → caindo → aterrissando com um corpo Character, pé no degrau e quadril descendo na beirada, cabeça olhando com limite, mão na alavanca pelo Lua, animação por cima, arquivo e o Smart Setup jogando com W), a RHI (textura enviada e lida de volta, framebuffer, face de cubo e camada de pilha, cópia, programa com uniform, mistura somando, desenho instanciado em pedaços do buffer, erro de shader com o motivo, classes da engine por cima e tudo liberado), a etapa 1 do Vulkan (os 14 programas em SPIR-V válido, leitura da reflexão com bloco e texturas sem conflito, máquina sem driver falhando com o motivo, instância e placa Vulkan 1.3, superfície da janela e memória pelo VMA), a etapa 2 do Vulkan (a mesma cena no OpenGL e no Vulkan, comparada pixel a pixel, com profundidade igual e nenhuma mensagem da camada de validação; sRGB copiado e reduzido como no OpenGL), a etapa 3 do Vulkan (o jogo inteiro abrindo a cena `visual.vscene` nos dois backends e dando a mesma imagem), a etapa 4 do Vulkan (escolha automática, máquina sem Vulkan abrindo com OpenGL e a interface do Dear ImGui desenhada pelo Vulkan com uma imagem da engine), o frustum culling e as malhas divididas (planos, caixa girada, 400 cubos com a mesma imagem com e sem culling, 2 malhas para 401 objetos, malha mexida ganhando a sua, apagar e limpar soltando os buffers), a versão nos arquivos (conversão 1 → 2 → 3, arquivo mais novo, conversão faltando, cópia do original da cena e do projeto), o salvamento automático (session.lock, cópia sem `.tmp`, queda, editor que caiu, outro editor aberto, fechar direito), o Aprender (leitor de Markdown, todos os guias e as imagens e links deles, os 8 modelos), o OpenGL ES 3.0 do celular (a RHI inteira no ES, arame por linhas, pixels RGB e Red, alvos HDR, e o jogo com a mesma imagem do OpenGL), os gestos de toque (tap, dois toques, segurar, folga do arrastar, 2 dedos) e os scripts de exemplo jogando sozinhos (anda, pula, pega moeda, o inimigo tira vida, a porta abre, a chegada troca para o menu, o botão Jogar do menu funciona) e cenas/prefabs em arquivo (salvar → abrir → salvar dá o mesmo texto; arquivos quebrados não derrubam nada). Compile e rode o alvo `Vertex_Tests`; ele termina com "todos os testes passaram". Passam com as duas físicas.

O editor tem um autoteste que usa a interface de verdade (cliques e teclas simulados): `Vertex_Editor <pasta-vazia> --selftest`. Ele clica na cena, duplica, coloca um objeto dentro de outro, desfaz/refaz, apaga, foca, arrasta a seta do gizmo, salva e abre de novo, e testa o Play/Pause/Stop; termina com "181 de 181 verificacoes ok" (180 com a física simples, que não tem carro). Desde a fase 3 ele também testa o Play: a física roda, W move a câmera só com a cena em foco, pausar congela, avançar um frame anda, o Stop devolve posição, cor e apaga o que foi criado, e a câmera do jogo é selecionável. Desde a fase 4: o inspetor lê as variáveis do script, o script roda no Play com o valor do inspetor, salvar o `.lua` no Play recarrega na hora, e um erro aparece no Console com a linha sem parar o editor. Desde a fase 5: exportar gera o executável com o nome do jogo, leva cenas, scripts, shaders e o som citado pelo script, deixa de fora o que ninguém usa, gera o `.iss` e o `Data.vpak`, e não deixa exportar por cima do projeto. Desde a fase 6: cria luz pelo menu, o modelo com esqueleto ganha animador e as partes usam os ossos do pai, pré-visualizar anima no editor, no Play a animação inicial toca sozinha e o personagem Character cai e para no chão. Na parte visual: cria fogo e luzes com sombra pelo menu, desenha sombras de spot e lâmpada, céu, vidro, partículas e pós-processamento sem nenhum erro de OpenGL, e confere na imagem que o céu em gradiente e o neon aparecem. Na última parte: cria terreno e sobe o chão com o pincel arrastando o mouse, cria o carro pelo menu, e no Play o carro assenta no terreno com as rodas acompanhando e a porta fica presa na dobradiça. No editor de cenário: criar terreno já vem plano e no modo de pincéis, `]` aumenta o pincel, `0` escolhe Pintar e arrastar o mouse pinta (Ctrl+Z desfaz), `9` abre um buraco, clicar no ícone da barra troca o pincel e Esc sai do modo; `-` escolhe Folhagem, arrastar planta grama embaixo do mouse (e ela aparece na cena), Ctrl+Z tira, e *Encher com água* cria o lago na altura escolhida. Na camada Vertex Editor: comandos sem atalho repetido, Alt+2 liga o arame, Ctrl+clique junta objetos na seleção, Delete apaga todos e Ctrl+Z traz de volta, objeto travado não é selecionado pela cena, criar terreno liga a ferramenta Terreno, Shift+3 troca para Folhagem e Esc desliga, salvar/aplicar arranjo, fechar e reabrir painel, aviso "Cena salva" e troca de tema. No Editor de Material: criar e abrir um `.vmat`, aplicar liga o objeto, a cor nova aparece na hora só no objeto ligado, aba com `*` que não fecha sem salvar, pré-visualização desenhada e girando ao arrastar, Ctrl+Z/Ctrl+Y/Ctrl+S no painel agem no material, miniatura renderizada, abrir outro pergunta antes, descartar volta os objetos, renomear mantém a ligação, reabrir a cena pega o `.vmat` do disco e apagar o arquivo desliga os objetos. No Gameplay Composer: acha a biblioteca, adiciona Interagível + Porta (sem repetir), Ctrl+Z/Ctrl+Y, salva e abre com conexões, e no Play a porta trancada recusa, a chave vai para o Inventário, a porta gira 90° e acende a lâmpada, e o Stop volta tudo. Em Vida e navegação: Vida e mecânicas com Ctrl+Z/Ctrl+Y, navegação gerada contornando a parede, e no Play o inimigo vê o jogador, contorna a parede e ataca; o Stop volta a vida e a posição. No Smart Setup: soltar o boneco mostra a oferta, Criar Personagem Jogável monta tudo num passo, Ctrl+Z desfaz tudo, e no Play a tecla W anda com o personagem; soltar o carrinho oferece Criar Veículo, Ctrl+Z/Ctrl+Y, e no Play o W acelera o carro; placa vira porta e moeda vira coletável. Nos prefabs: Salvar como prefab liga o objeto, a barra no Inspetor conta a mudança da cópia, Aplicar muda a outra cópia, o modo prefab mostra só ele, Ctrl+S grava, Voltar à cena atualiza as duas cópias, Reverter e Ctrl+Z. A tela inicial ocupa a janela sem o editor atrás e Esc volta. No Editor de UI: nova tela, botão, Ctrl+Z no painel, salvar, arrastar para a cena e a tela aparecendo no Play. No Script Visual: novo gráfico, ligar bloco, Lua gerado na hora, ligar no cubo e, no Play, o valor guardado e o cubo girando. No Perfilador: física, scripts e render medidos no Play, e fechar para de medir. Na iluminação: céu físico ao meio-dia com luz ambiente azulada vinda de cima, sonda de luz calculada sozinha e pelo menu Ferramentas, pinheiros longe virando impostores, esfera longe com a malha simplificada, meia-noite escura com a luz fraca da lua, tudo sem erro de OpenGL.

Convenções:
- Rotações em **radianos** (`Vertex::Radians(45.0f)` converte). FOV da câmera em graus.
- `DirectionalLight::SetDirection` = direção em que os raios **viajam** (ex.: `(0, -1, 0)` = sol a pino).
- Objetos podem ser criados a qualquer momento, inclusive durante o jogo; a malha é enviada à GPU automaticamente.
- Material sem shader usa o shader padrão.
- Arquivos `.cpp`/`.h` novos dentro de `Engine/` entram no build sozinhos (rode o CMake de novo).

## Estrutura

```
Engine/
  Core/       Engine (loop), AssetCache (texturas/modelos), GameManifest (game.vgame), AssetPack (Data.vpak),
              FileSystem, Settings (JSON), main
  Input/      Input (teclado, mouse e controle)
  Math/       Vector3, Matrix4, Transform
  Renderer/   Renderer, Camera, DirectionalLight
  RHI/        camada grafica (RHI.h, ShaderReflection), backend OpenGL (OpenGL/) e backend Vulkan (Vulkan/)
  Rendering/  Shader, Texture, Mesh, GPUMesh, Material, ShadowMap,
              Model, ObjLoader, GltfLoader, MeshSource, RenderTarget
  Audio/      AudioSystem (efeitos, som 3D, música)
  UI/         Font, UIRenderer (texto e retângulos 2D)
  Debug/      DebugUI (Dear ImGui com docking), TransformGizmo (ImGuizmo)
  Physics/    PhysicsWorldJolt (Jolt), PhysicsWorld (física simples), PhysicsTypes
  Scripting/  ScriptSystem (scripts Lua: API do motor para o Lua, erros, recarga)
  Scenes/     Scene, GameObject, SceneSerializer (cenas e prefabs em JSON), FreeCameraController,
              StandardBehaviors (comportamentos prontos, usados pelo jogo e pelo Play do editor)
Player/       Vertex_Player (o executável dos jogos exportados)
Editor/       Vertex_Editor: EditorApp (janela, menus, projetos, desfazer), EditorScene (painel da cena),
              EditorPanels (hierarquia, inspetor, assets, console), EditorPlay (Play/Pause/Stop e
              câmera do jogo), EditorExport + GameExporter (exportar), EditorProject, EditorPicking,
              UndoStack, EditorConsole, EditorSelfTest
Shaders/      basic.vert/.frag (PBR), shadow.vert/.frag
Assets/       Scenes/, Scripts/ (exemplos Lua), Prefabs/, Textures/, Models/, Sounds/ e Fonts/
docs/         ScriptsLua.md (manual da API em Lua)
Tests/        testes automáticos (alvo Vertex_Tests)
External/     SDL3, SDL3_image, miniaudio (áudio), stb_truetype (fontes), stb_vorbis (OGG), cgltf (glTF),
              JoltPhysics (física), lua-5.4.8 + sol2 (scripts), imgui (branch docking), ImGuizmo (gizmo), nlohmann (JSON), entt (ECS)
```

## O que foi corrigido nesta versão

**Não compilava fora do Visual Studio / risco de crash**
- `SDL_GL_GetProcAddress` devolve ponteiro de *função*; guardar em `void*` não é C++ válido (GCC/Clang recusam). As funções OpenGL também não tinham a convenção `APIENTRY`, o que corrompe a pilha em Windows 32 bits. Agora há um carregador único (`RHI/OpenGL/GL.h`, só o backend usa) e as classes ficaram bem menores.
- `CmakeLists.txt` → `CMakeLists.txt` (Linux/macOS exigem o nome exato) e `opengl32` não é mais linkado (era só Windows e desnecessário).

**Bugs de execução**
- Shaders e textura só eram encontrados se o programa rodasse da raiz do projeto. Agora o CMake copia as pastas para junto do executável e `FileSystem::ResolvePath` procura em vários lugares.
- **Sombras invertidas:** o shader e o ShadowMap usavam convenções opostas para a direção da luz, então a câmera de sombra ficava do lado errado e faces iluminadas saíam pretas.
- `Scene` guardava objetos direto em `std::vector`: criar um 2º objeto invalidava a referência do 1º (crash ou corrupção de memória). Agora usa `unique_ptr`.
- Objetos criados depois do `InitializeRenderer` (ou com malha trocada) nunca apareciam.
- `Scene::Clear()` não liberava as malhas da GPU (vazamento).
- Textura de cabeça para baixo (faltava inverter na carga), sem mipmaps (cintilava) e sem sRGB.
- Cores arco-íris dos vértices do cubo tingiam a textura.
- Normais erradas com escala não uniforme (agora há uma *normal matrix*).
- Imagem muito escura: faltavam tone mapping e correção de gamma; ambiente era 3%.
- `Texture::Unbind` desligava a textura da unidade errada (desligava o shadow map).
- `LookAt` gerava NaN olhando reto para cima/baixo; a câmera não limitava o pitch.
- Em falha no meio da inicialização o contexto OpenGL vazava e o SDL era finalizado fora de ordem.
- Delta time com resolução de 1 ms (agora usa o contador de alta precisão).
- macOS: faltava a flag *forward compatible* para OpenGL 3.3 core.
- `glGetUniformLocation` era chamado várias vezes por objeto, todo frame (agora tem cache).

## O que falta para "terminar" (roteiro sugerido)

Uma engine nunca fica 100% pronta. Em ordem de prioridade para conseguir fazer um jogo:

1. ~~Carregar modelos 3D~~ **feito** (OBJ e glTF/GLB). ~~Animação com esqueleto~~ **feito** (fase 6), com troca suave.
2. ~~Colisão e física~~ **feito**, agora com *Jolt Physics*. ~~Cápsula, cilindro, malha, controlador de personagem, terreno, juntas e veículos~~ **feito** (fase 6).
3. ~~Áudio~~ **feito** (miniaudio).
4. ~~Texto na tela~~ **feito** (stb_truetype). ~~Botões, sliders, caixas, listas e telas prontas (menu, pausa, opções, fim de jogo)~~ **feito** (fase 6), com teclado e controle. *Dear ImGui* já está integrado para ferramentas.
   - ~~Controle (gamepad)~~ **feito**. A Fase 1 está completa.
5. ~~Mais luzes~~ **feito** (fase 6): luzes pontuais e spots, até 8 por vez, com sombra (4 spots e 2 lâmpadas).
6. ~~Gerenciador de recursos~~ **feito**: texturas e modelos têm cache, e cópias do mesmo modelo dividem a malha na GPU.
7. **Componentes**: o *EnTT* já está disponível na cena para os dados do jogo; falta decidir se os `GameObject` migram para ECS.
8. ~~Salvar/carregar cenas~~ **feito** (fase 1 do roteiro do editor), com prefabs e troca de cena.
   - ~~Editor visual~~ **feito** (fase 2 do roteiro): `Vertex_Editor`. Play/Stop dentro do editor **feito** (fase 3). Scripts Lua **feito** (fase 4). Exportar o jogo **feito** (fase 5). O editor está completo; daqui em diante, fase 6 conforme os jogos pedirem.
9. ~~Hierarquia~~ **feito** (`SetParent`).
10. **Otimizações**: ~~frustum culling~~ **feito**; falta ordenar por material. ~~Instancing~~ **feito** para a folhagem.
11. ~~Visual~~ **feito** (fase 6): céu (gradiente e foto 360) com reflexos, normal map, metal/aspereza, brilho próprio, transparência, bloom, FXAA, névoa, correção de cor e partículas. ~~Sombras em cascata~~ **feito**.

12. **Rumo à 1.0**: ~~Vulkan~~ **feito** (com volta automática ao OpenGL). ~~Versão nos arquivos com conversão~~, ~~salvamento automático e recuperação~~, ~~instalador e pacotes para Windows e Linux~~ e ~~tutorial e modelos de projeto~~ **feitos**. Falta testar em placas de vídeo de verdade (AMD, NVIDIA, Intel) e corrigir o que aparecer.
13. **Depois da 1.0: versão para celular** (Android/iOS, estilo Godot), para quem não tem PC. Já preparado: o editor não depende de caminhos de PC (dados do usuário em `SDL_GetPrefPath`), salva quando o app vai para segundo plano, os guias abrem dentro do editor e a interface tem tamanho ajustável. ~~OpenGL ES 3.0~~ **feito** (etapa 1). ~~Modo toque do editor~~ **feito** (etapa 2: gestos, interface maior, arranjo de celular). Faltam: o app Android (APK/AAB), controles na tela para os jogos e testes em celulares de verdade. Veja [docs/Mobile.md](docs/Mobile.md).

Dica: `Assets/Textures/test.png` tem 5824×3264 (≈76 MB na GPU). Para jogos, 1024 ou 2048 px costuma bastar.
