# Perfilador

**Janela → Perfilador** (abre ao lado do Console) mostra quanto cada parte da engine gasta por frame.

- **Cabeçalho:** FPS, tempo médio do frame, último frame e pico.
- **Gráfico:** os últimos 240 frames, com linhas de 60 e 30 FPS. A barra fica laranja acima de 16,7 ms e vermelha acima de 33 ms. Passe o mouse para ver o valor; **Pausar gráfico** congela a imagem.
- **Partes:** média, pico e % do frame de cada parte, da mais pesada para a mais leve: Lógica dos objetos, Vida e navegação, Física, Animações, Partículas, Scripts (Lua), Telas de UI, Render da cena e o próprio editor. Passe o mouse para ver quantas vezes rodou e uma dica.
- **Dica:** o que fazer com a parte mais pesada (ex.: física com colisores de malha → use caixa/cápsula).
- **Contadores:** objetos, desenhados, draw calls, objetos com colisor, luzes/partículas, scripts rodando, memória do programa e memória do Lua.

Física, scripts e telas só gastam tempo no **Play**. Editando, aparece só o render e o editor.

O perfilador só mede com o painel aberto. Fechado, as marcas não custam nada.

## Código

`Engine/Core/Profiler.h/.cpp` (marcas `VERTEX_PROFILE("nome")` nos sistemas; cenário 35). O painel fica em `Editor/EditorProfiler.cpp`.
