# Vertex Editor — a camada própria de interface

O editor da Vertex (`Vertex_Editor`) usa o **Dear ImGui** só como infraestrutura (desenho, entrada, docking). Por cima dele existe a camada **Vertex Editor**, em `Editor/Framework/`. Ela define os componentes, os comandos, os temas, os arranjos e as ferramentas. Os sistemas da engine (`Engine/`) não conhecem essa camada nem o ImGui.

## Análise da arquitetura (antes da mudança)

- **ImGui:** versão de docking 1.93.1 WIP, já no projeto. Não foi trocada nem atualizada. Integração SDL3 + OpenGL 3 pelo `Vertex::DebugUI`, que continua igual.
- **Painéis:** eram funções do `EditorApp` (`DrawHierarchy`, `DrawInspector`…). Cada uma chamava `ImGui::Begin/End` com um nome fixo (`###Hierarchy`…). O arranjo inicial era montado com `DockBuilder`.
- **Viewport:** a cena é desenhada num `RenderTarget` e mostrada com `ImGui::Image`. Clique, gizmo e câmera ficam em `EditorScene.cpp`.
- **Seleção:** um só objeto (`selectedId`). A hierarquia é montada a partir do pai de cada objeto. O inspetor é escrito à mão por componente.
- **ImGui na engine:** só nas ferramentas de depuração do jogo (`Engine/Debug`, tecla F1). Nada de runtime (física, render, cena, scripts) depende do ImGui.

## Peças

| Arquivo | O que é | Usa ImGui? |
|---|---|---|
| `VxPalette.h/.cpp` | `VxColor` e `VxPalette`: papéis de cor (fundo, painéis, destaque, seleção, texto…), temas prontos e leitura/escrita `#RRGGBB` | não |
| `VxCommands.h/.cpp` | `VxCommand`, `VxShortcut`, `VxCommandRegistry`: ações com rótulo, menu, ícone, atalho trocável, habilitado/marcado | não |
| `VxLayouts.h/.cpp` | `VxLayoutStore`: arranjos de painéis salvos com nome (`<preferências>/layouts/*.vlayout`) | não |
| `VxTools.h/.cpp` | `VxTool` e `VxToolRegistry`: módulos (ferramentas) com painel, comandos, itens de menu e controle do viewport | não |
| `VxNotifications.h/.cpp` | fila de avisos (somem sozinhos; repetidos viram "x3") | não |
| `VxIcons.h` | lista de ícones vetoriais | não |
| `VertexUI.h` | **os componentes** (o cabeçalho não inclui o ImGui) | — |
| `VertexUI.cpp` + `EditorTheme.cpp` | implementação dos componentes e do tema | sim (só aqui) |

Componentes em `VertexUI.h`:

- Janelas e painéis: `VertexWindow`, `VertexPanel`, `VertexPanelHost`, `VertexDockspace`.
- Barras e menus: `VertexToolbar`, `VertexMenuBar`.
- Controles: `VertexButton` (Primary, Secondary, Ghost, Danger, com hover/foco/pressionado/desabilitado), `VertexIcon`, `VertexTab`.
- Inspetor: `VertexInspector` (cabeçalho de componente com menu Remover/Voltar ao padrão) e `VertexProperty` (grade nome | campo: Float, Int, Slider, Vec3 com X/Y/Z coloridos e cadeado de proporção, Color, Bool, Enum, Text, Asset, ReadOnly). A validação é feita por `VxValidate`, e todo campo entra no desfazer.
- Avisos e janelas: `VertexNotification`, `VertexModal` (inclui `Confirm`), `VertexContextMenu`.
- Navegador: `VertexAssetBrowser`, que classifica os arquivos e define os filtros.

## Como o editor usa a camada

- `EditorShell.cpp` monta tudo:
  - registra os painéis e todos os comandos;
  - desenha a barra de menus e a barra principal a partir dos comandos;
  - cuida do dockspace e do arranjo padrão (Hierarquia | Viewport | Inspetor+Console, Navegador de Conteúdo embaixo);
  - cuida das Preferências (Aparência, Atalhos, Arranjos) e salva a janela, os painéis abertos, o tema, a paleta e os atalhos.
- `EditorTools.cpp` tem o **Editor de Terreno** e o **Editor de Folhagem** como módulos `VxTool`.
- `EditorContentBrowser.cpp` tem o Navegador de Conteúdo.
- Os painéis antigos (hierarquia, inspetor, console) já usam janela, painel, propriedades e menus da camada. Alguns trechos internos de layout ainda chamam o ImGui direto dentro de `Editor/`; a migração deles pode continuar aos poucos.

## Criar um comando (aparece no menu, na tela de atalhos e pode ir para uma barra)

```cpp
VxCommand c;
c.id = "view.wireframe";            // único; é o que vai para as preferências
c.label = "Arame (wireframe)";
c.menu = "Viewport";                // "" = só atalho/barra
c.group = "modo";                   // mudou de grupo = separador
c.icon = static_cast<int>(VxIcon::Wireframe);
VxShortcut::Parse("Alt+2", c.defaultShortcut);
c.action  = [this]() { renderer.SetWireframe(true); };
c.enabled = [this]() { return project.IsOpen(); };
c.checked = [this]() { return renderer.GetWireframe(); };
commands.Register(c);
```

## Criar uma ferramenta (módulo)

```cpp
class MinhaFerramenta : public VxTool
{
public:
    const char* Id() const override { return "minha"; }
    const char* Name() const override { return "Minha Ferramenta"; }
    int Icon() const override { return static_cast<int>(VxIcon::Tools); }
    bool CanActivate() const override { return true; }
    void OnActivate() override { /* liga */ }
    void OnDeactivate() override { /* desliga */ }
    bool HasPanel() const override { return true; }
    void DrawPanel() override { /* VertexProperty... */ }
    bool HandleViewport(const VxViewportContext& ctx) override { return false; }   // mouse na cena
    void DrawViewportOverlay(const VxViewportContext& ctx) override {}
    void RegisterCommands(VxCommandRegistry& commands) override { /* atalhos próprios */ }
};

tools.Register(std::make_unique<MinhaFerramenta>(), &commands);
```

A ferramenta ganha estas entradas sem mudar o resto do editor:

- item no menu **Ferramentas**;
- botão na barra principal;
- painel encaixado como aba do Inspetor;
- atalhos trocáveis.

Editores de animação, partículas, UI, script visual e sequencer ainda não existem como ferramentas. A arquitetura está pronta para recebê-los, mas não foram criados botões sem função.

## Editor de Material

Painel *Editor de Material* (`Editor/EditorMaterialEditor.cpp`), aberto com dois cliques num `.vmat`, por *Editar material* no menu do arquivo ou no componente Material do Inspetor. Abre como aba ao lado do Inspetor.

- **Pré-visualização 3D ao vivo:** esfera, cubo, plano ou cilindro, com céu e reflexos; arrastar gira, a roda aproxima, dois cliques voltam. Soltar uma imagem na pré-visualização usa como textura.
- **Propriedades:** cor, metálico, rugosidade e textura; normal map e força; mapa metal/aspereza; cor, força e mapa de brilho; tipo de transparência, opacidade, limite do recorte e dois lados; repetição U/V. Os campos de textura mostram miniatura e aceitam imagens arrastadas do Navegador.
- **Desfazer próprio:** com o painel em foco, Ctrl+Z, Ctrl+Y e Ctrl+S agem no material (100 passos). *Descartar* volta ao arquivo.
- **Objetos ligados:** aplicar um `.vmat` liga o objeto ao arquivo (`"asset"` na cena). Mexer no material muda na hora todos os objetos ligados. Mudar um valor no Inspetor desliga o objeto (passa a ter material próprio). Renomear ou mover o arquivo mantém a ligação; apagar desliga.
- **A cena guarda uma cópia dos valores:** o jogo exportado não precisa ler o `.vmat`. Ao abrir uma cena, o editor atualiza os objetos ligados com o `.vmat` do disco e avisa se algo mudou.
- **Miniaturas:** o Navegador mostra cada material numa esfera renderizada.
- A lógica (documento, desfazer, ligação) fica em `Editor/MaterialDocument.h/.cpp`, sem ImGui, e é testada no cenário 28.

## Preferências salvas (`editor.json` na pasta de preferências do usuário)

- **Tamanho da interface:** escala.
- **Tema:** tema base e cores alteradas pelo usuário.
- **Atalhos:** só os que diferem do padrão. Um atalho já usado por outro comando passa para o novo e o antigo fica sem.
- **Janela:** posição, tamanho, se estava maximizada.
- **Painéis:** quais estavam abertos.
- **Viewport:** sombreado ou arame.
- **Arranjos:** o último arranjo aplicado. As posições e as abas de todos os painéis ficam no `editor_layout.ini` (ImGui), e os arranjos com nome em `layouts/`.
- **Navegador:** visualização em grade/lista, tamanho das miniaturas e filtro.

## Paleta padrão (Vertex Escuro)

| Papel | Cor |
|---|---|
| Fundo principal | `#0A0F14` |
| Painéis | `#111821` |
| Painéis secundários | `#1A2330` |
| Destaque (azul-ciano) | `#00B8FF` |
| Seleção | `#0080FF` |
| Texto | `#E5EDF5` |

Também existem os temas "Meia-noite", "Grafite" e "Vertex Claro". Qualquer cor pode ser ajustada em *Editar > Preferências > Aparência*.
