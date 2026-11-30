# Desempenho: frustum culling e malhas divididas

Duas otimizações automáticas, sem nada para configurar.

## Frustum culling (não desenhar o que está fora da câmera)

A cada passada, o renderizador monta o "tronco de pirâmide" que a câmera enxerga (`Engine/Math/Frustum.h`, 6 planos tirados da matriz de projeção × vista) e pula o que está todo fora dele:

| Onde | Contra o quê |
|---|---|
| Objetos da cena (sólidos e transparentes) | a câmera |
| Sombras do sol (simples e em cascata), spots e as 6 faces das lâmpadas | o alcance de cada luz: um objeto fora da câmera mas dentro da sombra continua fazendo sombra |
| Folhagem (células de plantas e impostores) | a câmera e, na sombra, o alcance da luz |
| Sondas de luz | a câmera de cada face da sonda |

Cada objeto usa a caixa da sua malha (`GameObject::GetLocalBounds`). A caixa fica guardada e é refeita quando a malha muda. Ela vai para o mundo com a matriz do objeto, e a escolha erra sempre para o lado de desenhar a mais:
- objeto com esqueleto ganha a caixa dobrada (a pose pode sair da malha parada);
- a água é sempre desenhada (as ondas mexem os vértices no shader);
- as células de folhagem ganham 1 m a mais por causa do vento.

**Resultado nas cenas de exemplo** (`Vertex_Engine --frames 12 --screenshot`, que agora escreve uma linha `Quadro:` com estes números):

| Cena | Objetos desenhados | Draw calls | Plantas |
|---|---|---|---|
| corrida | 248 → 102 | 1268 → 1011 | 22473 → 18418 |
| mundo | 24 → 16 | 112 → 112 | — |
| natureza | 2 → 2 | 37 → 90 | 36780 → 29266 |

As 8 cenas saem iguais pixel por pixel com e sem culling, no OpenGL e no Vulkan. Na natureza os draw calls sobem porque células vizinhas visíveis viram um desenho só, e as que saem da tela partem essas sequências: são menos plantas em mais desenhos (todos pequenos).

Para comparar: `VERTEX_NO_CULLING=1` desliga o culling, e `Renderer::SetFrustumCulling(false)` faz o mesmo pelo código. A barra de status do editor mostra quantos objetos ficaram fora da câmera.

## Malhas divididas entre cópias

Antes, cada objeto mandava a sua malha para a placa, mesmo 400 cópias do mesmo cubo. Agora modelos e primitivas (cubo, plano, esfera, cilindro, triângulo) vão pelo `Renderer::UploadSharedMesh`:
- a malha é reconhecida pelo conteúdo (vértices e índices, uma soma de 128 bits), e cópias iguais usam os mesmos buffers;
- cada objeto guarda só uma referência, e os buffers saem com a última cópia (`DestroyGPUMesh`);
- se um script mexe na malha de uma cópia (`GetMesh()` + `MarkMeshDirty()`), ela passa a ter a sua, e as outras continuam dividindo;
- terreno, água e malhas montadas no código mudam o tempo todo e continuam com uma malha cada;
- o LOD (versões simplificadas) também é guardado por malha, então as cópias dividem as versões simplificadas.

Nas cenas de exemplo, a corrida tem 246 objetos em 22 malhas, a arena 21 em 8 e o mundo 23 em 4.

## Teste

O teste 48 cobre:
- os planos do frustum: frente, atrás, lado, depois do limite e caixa grande atravessando;
- a caixa girada;
- 400 cubos com a câmera olhando para um lado: 80 desenhados e 321 cortados, com a mesma imagem com e sem culling;
- as 2 malhas na placa para 401 objetos;
- a malha mexida virando uma terceira;
- apagar um objeto soltando a referência e limpar a cena levando os buffers.
