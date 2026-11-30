# Versão mobile

O objetivo é criar jogos no celular, sem PC, no estilo do Godot. O trabalho está dividido em etapas.

| Etapa | O que é | Situação |
|---|---|---|
| 1 | OpenGL ES 3.0, a API gráfica de todo Android | **feita**: as 8 cenas saem idênticas ao OpenGL 3.3 ([RHI.md](RHI.md)) |
| 2 | Editor no modo toque | **feita** (esta página) |
| 3 | App Android do editor (APK) | **em andamento**: o projeto do app está pronto (`android/`); o APK sai do GitHub Actions |
| 4 | Jogos no celular: controles na tela e exportar | a fazer |
| 5 | Testes em celulares de verdade e ajustes de desempenho | a fazer |

## Modo toque (etapa 2)

**Como ligar:** *Editar > Preferências > Aparência > Modo toque*.
- **Automático** (padrão): liga sozinho no primeiro toque na tela. No celular e no tablet, já abre ligado.
- **Ligado / Desligado**: força um dos dois.
- `Vertex_Editor --toque` abre já ligado, para testar no PC.

**Interface:**
- Botões, campos, abas e barras de rolagem maiores, com folga para o dedo.
- Arrastar o dedo num painel rola a lista. Não move a janela nem arrasta o item.
- Para arrastar um item (*drag & drop*), segure um instante e depois arraste.
- Segurar o dedo em cima de um painel faz o mesmo que o botão direito (menus de contexto).
- O teclado da tela aparece sozinho nos campos de texto (o SDL cuida disso no Android).

**Na cena:**

| Gesto | O que faz |
|---|---|
| Toque | Seleciona o objeto |
| Dois toques | Foca o objeto tocado |
| 1 dedo arrastando | Gira a câmera em volta do ponto da frente. Em cima do gizmo, move, gira ou escala o objeto |
| 2 dedos | Arrastar move a vista; abrir e fechar aproxima e afasta (pinça) |
| Segurar | Abre o menu da cena (criar, colar, etc.) |

Uma barra de botões grandes fica no canto da cena: **Focar**, **Duplicar**, **Apagar**, **Desfazer** e **Menu**.

**No celular (app Android):**
- Abre sempre deitado (nas duas direções) e em tela cheia, sem as barras do sistema.
- Nada fica embaixo do entalhe da câmera nem dos cantos arredondados (área segura do Android).
- O botão "voltar" do Android fecha o menu ou a janela aberta e para o Play. Ele não fecha o app sem querer.
- Uma linha só no topo: **Menu**, Desfazer, Refazer, Salvar, Criar, Play, Pausar, **⋯** e o nome da cena.
- A cena ocupa todo o espaço da esquerda (sem a aba "Viewport").
- No canto de cima da cena, uma coluna com mover, girar, escalar, eixos do mundo/objeto, encaixe e grade. No canto de baixo, Focar, Duplicar, Apagar, Desfazer e Menu.
- À direita, os painéis em abas, com o nome inteiro. As que não cabem ficam acessíveis pelas setas da barra de abas, e as listas rolam com o dedo.

**Tela pequena (celular):**
- **Em pé:** a cena em cima e, embaixo, um painel por vez em abas (Hierarquia, Inspetor, Navegador, Console e as ferramentas).
- **Deitado:** a cena à esquerda e as abas à direita.
- Os menus do topo viram um só botão **Menu**.
- A barra principal fica só com Desfazer, Refazer, Salvar, Criar, Play e Pausar. O resto vai no botão **⋯**.
- A barra da cena esconde os campos de passo e a velocidade da câmera.
- A tela é considerada "de celular" quando está em pé ou tem menos de 1000 × 600 pontos (no tamanho de interface atual). Tablets e PCs com tela de toque ficam com o arranjo normal, só com os botões maiores.

**Como foi feito:**
- `Editor/TouchGestures.h/.cpp` reconhece os gestos (toque, dois toques, segurar, arrastar com folga, 2 dedos). Não usa SDL nem ImGui e é testado no cenário 53.
- `Editor/EditorTouch.cpp` liga os gestos ao editor: câmera, rolar, segurar = botão direito, barra de botões e arranjo do celular.
- O 1º dedo continua virando mouse pelo próprio SDL, então todos os botões do editor já funcionam com o dedo.
- O autoteste do editor manda eventos de dedo de verdade para o SDL: gira, faz a pinça, segura, rola o Console e troca entre o arranjo do celular em pé e o do PC.

## O que falta

**Etapa 3: app Android do editor**
- Projeto Gradle a partir do `android-project` do SDL 3.4.16. A engine e o editor viram a `libmain.so` (NDK, arm64-v8a).
- Arquivos da engine (Shaders, Assets, docs) dentro do APK, copiados para a memória do app na primeira vez.
- Projetos na pasta do app. Importar e exportar arquivos pelo seletor do Android.
- Ciclo de vida do Android: pausar, voltar, girar a tela, o botão "voltar", a área do entalhe, e o contexto gráfico que pode ser perdido em segundo plano.
- Qualidade gráfica para celular: sombras menores, sem SSAO, bloom leve, e menos quadros por segundo com o editor parado (bateria).
- Job no GitHub Actions que gera o APK do editor.

**Etapa 4: jogos no celular**
- Controles na tela para os jogos: joystick e botões virtuais ligados às ações do jogo, e toque como entrada nos scripts.
- Jogar o projeto no próprio celular (o Play do editor já roda).
- Exportar o jogo como APK:
  - **do PC**: um modelo Gradle;
  - **do celular**: um "APK modelo" já compilado, com o jogo e os arquivos colocados dentro e assinado no próprio aparelho, como o Godot faz.

**Etapa 5: testes e ajustes**
- Testar em celulares de verdade (Adreno, Mali, PowerVR), medir FPS e corrigir o que cada driver fizer diferente.
- Loja (Google Play): AAB, chave de assinatura e as regras de *targetSdk*.
- iPhone/iPad: precisa de um Mac com Xcode e de uma conta de desenvolvedor da Apple.
