# RHI (camada gráfica)

O renderizador não fala mais com o OpenGL direto. Ele pede para a **RHI** (`Engine/RHI/RHI.h`) coisas como "crie uma textura assim", "prenda esta textura num framebuffer" ou "desenhe com estas regras de profundidade e mistura". Embaixo dela fica um **backend**:

| Backend | Onde | Situação |
|---|---|---|
| OpenGL 3.3 | `Engine/RHI/OpenGL/` | pronto (é o de hoje e vai ser o plano B) |
| Vulkan 1.3 (puro) | `Engine/RHI/Vulkan/` | completo (etapa 4): editor, jogo e jogos exportados; escolhido sozinho quando a placa tem |

A imagem não mudou: 16 fotos de 8 cenas (editor e Play) saíram **iguais pixel a pixel** antes e depois da troca.

## Quem usa o quê

- **Só o backend chama OpenGL.** `Renderer*.cpp`, `Texture`, `Shader`, `RenderTarget`, `ShadowMap`, `GPUMesh`, `UIRenderer` e o autoteste usam a RHI.
- **A janela:** quem abre a janela pede as flags à RHI (`RHI::PrepareWindow`) e o `Renderer` cria o dispositivo (`RHI::CreateDevice`).
- **A interface do editor (Dear ImGui)** ainda desenha com o backend OpenGL dele. Os painéis mostram as imagens da engine pelo número nativo (`Texture::GetID()`, `RenderTarget::GetColorTexture()`). Quando o Vulkan desenhar, o ImGui troca para o backend Vulkan oficial dele (`imgui_impl_vulkan`, da mesma versão 1.93.1).

## Como é por dentro

- **Recursos são "handles"**: `TextureHandle`, `BufferHandle`, `FramebufferHandle`, `ProgramHandle`, `VertexInputHandle`, `RenderbufferHandle`. São números (0 = nenhum), e o código da engine nunca vê o nome do OpenGL.
- **Estado em pedaços neutros**: `SetDepthTest`, `SetDepthWrite`, `SetDepthFunc`, `SetCullMode`, `SetBlend(BlendState)` e `SetWireframe`. O backend Vulkan, que trabalha com *pipelines*, junta esses pedaços na hora do desenho.
- **Criar ou enviar textura não mexe no desenho**: o backend OpenGL usa uma unidade de textura reservada, que os shaders nunca usam.
- **Uniforms ainda vão por nome** (`Shader::SetFloat("uTempo", ...)`). No Vulkan, o bloco de uniforms é montado a partir da reflexão do SPIR-V (veja abaixo).

## Testar imagens iguais entre versões

`VERTEX_FIXED_TIME=1` faz cada frame valer 1/60 s (água, vento e nuvens também). Assim duas execuções dão a mesma imagem, e dá para comparar versões da engine pixel a pixel:

```
VERTEX_FIXED_TIME=1 Vertex_Editor <projeto> --scene Assets/Scenes/natureza.vscene --size 1920x1080 --frames 12 --screenshot a.png
```

## Vulkan

Vulkan **puro**: a engine fala direto com o driver, sem camada intermediária. O SDL3 continua cuidando da janela, do input e de achar o driver.

### O que precisa para compilar

- **Compilador de shader `glslangValidator`** (e o `spirv-val`, opcional, para conferir). No Windows vem no [Vulkan SDK](https://vulkan.lunarg.com/), e o CMake acha pela variável `VULKAN_SDK`. No Linux é o pacote `glslang-tools` (e `spirv-tools`).
- Sem o glslang, o CMake avisa e compila só o OpenGL. Também dá para desligar com `-DVERTEX_VULKAN=OFF`.
- Não é preciso instalar mais nada: os cabeçalhos do Vulkan, o **volk** (carrega as funções do driver; nada é linkado no executável) e o **VMA** (memória da placa) estão em `External/`. As versões e commits estão em `External/VULKAN_VERSIONS.txt`.

### Shaders: os mesmos arquivos para os dois

Os `.vert`/`.frag` de `Shaders/` continuam em GLSL 3.30, e o OpenGL lê esses arquivos direto. No build, cada programa listado em `cmake/VertexShaders.cmake` vira SPIR-V para Vulkan 1.3 em `bin/Shaders/spirv/<programa>/` (`vert.spv`, `frag.spv`, `reflection.txt` e as fontes originais), e o `spirv-val` confere o resultado.

- O glslang roda no modo `-R`, que junta os uniforms soltos num bloco só, o `VertexUniforms`. Por isso não foi preciso reescrever nenhum shader.
- Os bindings são fixos: o bloco de uniforms fica no **binding 0** e as texturas começam no **binding 1** (set 0). Sem essa regra, o glslang chegava a dar o mesmo número para o bloco e para a primeira textura.
- O `RHI::ShaderReflection` lê o `reflection.txt`: diz onde fica cada uniform no bloco (regras std140), inclusive elementos de array como `uSH[2]`, e o binding de cada textura.
- Programa novo: crie os arquivos em `Shaders/` e acrescente uma linha em `cmake/VertexShaders.cmake`.

### A placa (`Vulkan::VulkanContext`)

- Cria a instância Vulkan 1.3 e escolhe a melhor placa: dedicada > integrada > por software. A placa precisa ter *dynamic rendering* e *synchronization2* (padrão do Vulkan 1.3).
- Cria o device e a fila que desenha e apresenta na janela, e o alocador de memória (VMA).
- Liga a camada de validação quando existe e foi pedida, e conta os avisos.
- `Vulkan::Probe()` faz tudo e desmonta, com o motivo quando falha (sem driver, placa velha, sem recurso). É o que a engine vai usar ao abrir para decidir entre Vulkan e OpenGL.

### O backend que desenha (`Vulkan::VulkanDevice`) — etapa 2

`RHI::CreateDevice(Backend::Vulkan, janela)` cria o `VulkanDevice`, que implementa a mesma interface `RHI::Device` do OpenGL. Se não der (sem driver, placa sem Vulkan 1.3), devolve `false` e `RHI::GetLastError()` diz o motivo; o código que escolhe pode então abrir com OpenGL. Arquivos:

| Arquivo | O que faz |
|---|---|
| `VulkanDevice.cpp` | quadros (2 em voo), tela (swapchain, recriada ao mudar de tamanho ou de vsync), *rendering*, framebuffers, limpar, copiar (`Blit`), ler pixels e desenhar |
| `VulkanResources.cpp` | texturas (2D, pilha, cubo, mipmaps), renderbuffers, samplers, buffers e entrada de vértices |
| `VulkanPrograms.cpp` | programas (SPIR-V + reflexão), uniforms, *descriptor sets* e *pipelines* |
| `VulkanPixels.cpp` | conversão de pixels (RGB → RGBA, float ↔ half, profundidade 24 bits, BGRA da tela) |

Como o jeito "OpenGL" da RHI vira Vulkan:

- **Comandos na ordem.** Tudo vai para o *command buffer* do quadro. Ao desenhar, o backend abre um *rendering* no framebuffer ligado e só fecha quando precisa (outro framebuffer, cópia, envio de dados, `Present`). Enviar pixels ou mudar um buffer entra na mesma fila: desenhos anteriores veem o conteúdo antigo e os próximos, o novo, igual ao `glBufferSubData`.
- **Estado vira pipeline.** Profundidade, faces, mistura, arame, formato dos vértices e das imagens formam uma chave; cada chave nova cria um `VkPipeline`, guardado para os próximos desenhos (e num `VkPipelineCache`).
- **Uniforms pela reflexão.** Cada programa guarda uma cópia do bloco `VertexUniforms`. `Shader::SetFloat("uTempo", ...)` escreve na posição que a reflexão diz; no desenho o bloco vai para um buffer do quadro. `Shader::SetInt("uTextura", 3)` em um sampler guarda a unidade, como no OpenGL; sem textura na unidade, entra uma preta.
- **Achar o SPIR-V.** O `Shader` continua entregando o texto GLSL. O build guarda, ao lado de cada SPIR-V, as fontes que o geraram (`source.vert`/`source.frag`); o backend procura o programa com as mesmas fontes. Programa fora de `cmake/VertexShaders.cmake` (ou shader mudado sem recompilar) falha com uma mensagem dizendo isso.
- **Atributos não usados.** O backend lê do SPIR-V quais *locations* o vertex shader usa e deixa de fora os outros (o OpenGL ignora sozinho; o Vulkan reclamaria).
- **Coordenadas iguais às do OpenGL.** Viewport, `Blit` e `ReadPixels` contam as linhas de baixo para cima, e a imagem guardada numa textura fica igual à do OpenGL (o `gl_FragCoord` também). Só o desenho na tela (framebuffer 0) é virado, com viewport de altura negativa; o sentido das faces acompanha.
- **Profundidade de 0 a 1.** O OpenGL usa z de -1 a 1; o Vulkan, de 0 a 1. O build gera um `vulkan.vert` com um `main()` por fora que converte o z no fim. Os arquivos de `Shaders/` não mudam e a profundidade gravada fica igual (sombras, água e SSAO leem os mesmos números).
- **Simples primeiro.** As imagens ficam sempre no layout `GENERAL`, com barreiras completas entre passos, e cada desenho ganha seu *descriptor set*. É correto e fácil de conferir; afinar isso para placas de verdade está nos próximos passos. Formato de profundidade: D24 quando a placa tem, senão D32. Texturas de cor ganham a cadeia de mipmaps inteira na criação (o Vulkan não deixa acrescentar depois).
- **Camada de validação.** `VERTEX_VULKAN_VALIDATION=1` liga a `VK_LAYER_KHRONOS_validation` (do Vulkan SDK) se estiver instalada.

O teste 45 desenha a mesma cena nos dois backends, com as classes da engine (`Shader`, `Texture`, `RenderTarget`) e os shaders `debug`, `line` e `ui`: cubos com profundidade e faces cortadas, arame, linhas com mistura, desenho numa textura usada depois, interface 2D trocando o buffer entre desenhos, mipmaps, unidade sem textura, cópia para a tela e quadrado direto na tela. Depois compara: cerca de 0,3% dos pixels diferem, só em pontos soltos das linhas da grade, e a profundidade lida é a mesma. Com a camada de validação, nenhuma mensagem.

### O renderizador inteiro no Vulkan — etapa 3

`Vertex_Engine --vulkan` abre o jogo desenhado pelo Vulkan: sombras do sol (mapa simples e em cascata), sombras de spots e lâmpadas (cubos), céu físico e luz do céu, sondas, terreno pintado (pilhas de texturas), folhagem instanciada, impostores, água, partículas, névoa, SSAO, bloom, FXAA e a interface do jogo. Nada no renderizador mudou: tudo passa pela mesma RHI.

O que precisou ser acertado no backend para ficar igual ao OpenGL:

- **Unidades de textura por tipo.** No OpenGL cada unidade guarda uma textura 2D, uma pilha e um cubo ao mesmo tempo; soltar o cubo da unidade 10 não solta a 2D. O backend agora guarda os três.
- **Atributo que a malha não tem.** O `basic.vert` lê a matriz das instâncias (locations 6 a 9) mesmo quando não desenha folhagem. O OpenGL entrega (0, 0, 0, 1); o backend liga um buffer com esse valor (binding 2), em vez de deixar o Vulkan ler lixo.
- **Cópia de imagens sRGB.** O `Blit` do OpenGL (sem `GL_FRAMEBUFFER_SRGB`) copia os bytes sem converter; o do Vulkan converteria para linear e de volta. Agora a cópia passa por imagens RGBA8 comuns e dá o mesmo resultado (o terreno usa isso ao montar as pilhas). Os mipmaps sRGB já eram iguais (os dois misturam em linear). O teste 45 confere os três casos.
- **Profundidade bit a bit.** Com a extensão `VK_EXT_depth_clip_control` (quase todas as placas têm), o Vulkan usa o z de -1 a 1 como o OpenGL, com o vertex shader original (`gl/vert.spv`, gerado no build); sem ela, usa a conversão no shader da etapa 2.
- **Profundidade da tela velha.** Ao recriar a swapchain no meio de um quadro, a imagem de profundidade antiga ainda estava nos comandos desse quadro; agora ela é apagada só depois que o quadro termina (a camada de validação achou isso).
- **Tempo fixo no jogo.** `VERTEX_FIXED_TIME=1` agora também fixa o passo do `Vertex_Engine` (1/60 s), para comparar as fotos entre backends.

**Comparação** (`Vertex_Engine --frames 12 --screenshot`, 1280×720, as 8 cenas):

| Cena | Pixels diferentes (> 16 em algum canal) | Média |
|---|---|---|
| demo, personagem, plataforma, arena, visual | 0,000% | 0,000 a 0,005 |
| mundo | 0,006% | 0,26 |
| natureza | 0,007% | 0,10 |
| corrida | 2,47% | 1,89 |

A diferença da corrida vem do SSAO. O OpenGL e o Vulkan compilam os shaders por caminhos diferentes (GLSL direto × SPIR-V), e a profundidade de alguns pixels sai 1 unidade (de 16 milhões) diferente. O SSAO reconstrói a superfície a partir da profundidade e, longe da câmera, essa diferença mínima muda a sombra de contato numa faixa do chão. Com o SSAO desligado, a corrida fica em 0,05%. Com a camada de validação ligada, as 8 cenas dão 0 mensagens.

O teste 46 abre o jogo inteiro (`visual.vscene`) nos dois backends e compara as imagens.

O editor continua abrindo com OpenGL: a interface dele (Dear ImGui) ainda só tem o backend OpenGL ligado.

### Editor e escolha automática — etapa 4

**Escolha do backend.** Editor, `Vertex_Engine` e `Vertex_Player` abrem pelo `Renderer::CreateWindowAndDevice`, que tenta os backends na ordem da preferência:

| Preferência | Ordem | Onde muda |
|---|---|---|
| Automático (padrão) | Vulkan, depois OpenGL | — |
| Vulkan | só Vulkan (o editor cai no automático se não abrir) | `--vulkan`, Preferências |
| OpenGL | só OpenGL | `--gl`, Preferências |

`VERTEX_BACKEND=gl|vulkan|auto` também muda (útil em testes). Se o Vulkan não abre (sem driver, placa sem Vulkan 1.3, shader sem SPIR-V), a janela é fechada, outra é aberta com OpenGL, e `Renderer::GetFallbackReason()` guarda o motivo. O editor mostra a placa e esse motivo em Editar > Preferências > Gráficos, onde também dá para escolher (vale ao reabrir).

**Interface no Vulkan.** O Dear ImGui usa o `imgui_impl_vulkan` do mesmo commit do imgui que já estava no projeto (conferido arquivo por arquivo; veja `External/imgui/VERSAO.txt`). Só o `DebugUI` fala com ele:
- inicia com o dispositivo da RHI (`VulkanDevice::GetOverlayInfo`) e *dynamic rendering* no formato da tela;
- desenha por `VulkanDevice::RecordOnScreen`, direto na imagem da janela (sem virar: o ImGui já desenha com y para baixo);
- `Texture::GetID()` e `RenderTarget::GetColorTexture()` viram um *descriptor set* do ImGui (`ImGui_ImplVulkan_AddTexture`), criado sob pedido e apagado junto com a textura. Por isso esses dois passaram a devolver `std::uintptr_t` (64 bits): antes cortavam o número em 32 bits, o que no Vulkan dava imagem quebrada e travava.
- Como no OpenGL, textura sem mipmap aparece só com o nível 0 (o ImGui do Vulkan usa um sampler próprio, com mipmaps).

**Exportador.** O jogo exportado leva `Shaders/spirv/` (menos o `vulkan.vert`, que é só um passo do build), então também abre com Vulkan.

**Grade do editor.** As linhas da grade agora vão em pedaços de 4 m. O esmaecer com a distância usa a posição interpolada ao longo da linha, e o lavapipe interpola linhas longas sem corrigir a perspectiva (aparecia uma escada escura no fundo). Com os pedaços a grade fica igual nos dois backends; no OpenGL a imagem muda só nas linhas da grade.

**Conferido:**
- autoteste do editor no Vulkan: 181 de 181;
- teste 47: escolha automática, máquina sem Vulkan abrindo com OpenGL e a interface desenhando no Vulkan uma imagem da engine;
- as 8 cenas no editor (modo edição e modo jogo), OpenGL × Vulkan.

## OpenGL ES 3.0 (celular)

O backend OpenGL também roda em **OpenGL ES 3.0**, a API gráfica que todo Android (e iPhone) tem. É o mesmo código (`Engine/RHI/OpenGL/GLDevice.cpp`), com um modo `es`; o resto da engine não muda nada.

- **Escolher:** `--gles`, `VERTEX_BACKEND=gles` ou *Editar > Preferências > Gráficos > OpenGL ES 3.0*. No celular o automático já escolhe o ES. No PC, serve para testar como vai ficar no celular (o Mesa do Linux tem ES de verdade).
- **Shaders:** os mesmos arquivos. Na hora de compilar, `#version 330 core` vira `#version 300 es` com a precisão (`highp`) para float, int e cada tipo de textura. O símbolo `VERTEX_GLES` fica definido, caso um shader precise de um caminho só para o celular.
- **O que o ES não tem, e o que entra no lugar:**

| Falta no ES 3.0 | O que a engine faz |
|---|---|
| `glPolygonMode` (modo arame) | Monta um índice de arestas a partir de uma cópia dos índices e desenha linhas. O modo arame do editor e os colisores ficam iguais |
| `glDrawBuffer` | `glDrawBuffers` com um alvo |
| `GL_TEXTURE_CUBE_MAP_SEAMLESS` | Nada: no ES os cubos já são sem costura |
| Profundidade `DEPTH_COMPONENT24` com `GL_FLOAT` | Usa `GL_UNSIGNED_INT` |
| Pixels RGB numa textura RGBA8 | A textura vira RGB8 (o alfa é lido como 1, igual) |
| Ler pixels só do vermelho ou RGB | Lê RGBA e converte |
| Borda branca das sombras (`CLAMP_TO_BORDER`) | Precisa de `EXT_texture_border_clamp` (quase todos têm). Sem ela, estica a borda |
| Desenhar em texturas HDR (16F, 11F) | Precisa de `EXT_color_buffer_float` (quase todos os aparelhos de 2016 em diante). Sem ela, os alvos HDR viram RGBA8: some o brilho (bloom) forte, o resto fica igual |

O console mostra o que a placa tem: `OpenGL ES: alvos HDR sim, borda das sombras sim`. `VERTEX_GLES_MINIMO=1` finge um aparelho sem as duas extensões, para testar esse plano B no PC.

**Resultado aqui (Mesa llvmpipe, por software):** as 8 cenas saem **idênticas** ao OpenGL 3.3 (0 pixels diferentes). As 16 fotos do editor diferem só no texto do console (que mostra o nome do backend). O autoteste do editor dá 193/193 no ES. O cenário 43 dos testes (a RHI inteira) roda nos dois, e o 52 testa o que é só do ES.

Ainda não testado num celular de verdade: o desempenho em placas de celular (Adreno, Mali, PowerVR) e os drivers delas. Isso vem com o app Android (etapa 3 da versão mobile).

## Próximos passos

1. **Testar em placas de vídeo de verdade** (NVIDIA, AMD, Intel; Windows e Linux). Até aqui tudo rodou no lavapipe e no llvmpipe (por software).
2. **Desempenho do Vulkan:** barreiras mais finas, layouts próprios em vez de `GENERAL`, menos *descriptor sets* por desenho e envio de buffers sem fechar o *rendering*. Hoje, no lavapipe, o Vulkan já roda um pouco mais rápido que o OpenGL (abrir a natureza e desenhar 120 quadros: 53 s × 59 s), mas numa placa de verdade isso pesa mais.
3. Janelas do ImGui fora da janela principal (multi-viewport) continuam desligadas nos dois backends.
