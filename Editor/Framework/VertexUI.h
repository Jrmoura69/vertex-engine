#pragma once

/*
    ======================================================================
    Vertex Editor - componentes de interface
    ======================================================================

    E a camada oficial de interface do editor. Por dentro usa o Dear ImGui,
    mas este cabecalho nao inclui o ImGui: quem monta paineis usa os
    componentes abaixo (janela, painel, barra, botao, icone, abas,
    inspetor/propriedades, menus, avisos, janelas modais, menu de contexto,
    dockspace). Trocar a aparencia ou o comportamento de todos os paineis
    e mexer so aqui e no tema (EditorTheme).

    Os sistemas da engine (Engine/) nao conhecem esta camada nem o ImGui.
*/

#include "VxCommands.h"
#include "VxIcons.h"
#include "VxLayouts.h"
#include "VxNotifications.h"
#include "VxTools.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace VertexEditor
{
    // ------------------------------------------------------------------
    // Icone e botao
    // ------------------------------------------------------------------

    // Icone vetorial no cursor (size 0 = altura do texto; color 0 = prateado).
    void VertexIcon(VxIcon icon, float size = 0.0f, std::uint32_t color = 0);

    enum class VxButtonStyle
    {
        Primary,     // acao principal (azul cheio)
        Secondary,   // padrao (fundo do painel secundario)
        Ghost,       // so o texto/icone; fundo aparece no hover
        Danger       // apagar, remover
    };

    // Botao com estados (hover, pressionado, foco do teclado, desabilitado).
    // label pode ter "##id". width 0 = do tamanho do texto; -1 = a linha toda.
    bool VertexButton(const char* label, VxButtonStyle style = VxButtonStyle::Secondary, VxIcon icon = VxIcon::None,
                      bool enabled = true, float width = 0.0f);

    // Botao quadrado so com icone (barras de ferramentas). active = aceso.
    bool VertexIconButton(const char* id, VxIcon icon, const char* tooltip, bool active = false, bool enabled = true,
                          std::uint32_t iconColor = 0);

    // ------------------------------------------------------------------
    // Abas pequenas (controle segmentado): Grade | Lista, Arame | Sombreado
    // ------------------------------------------------------------------
    struct VxTabItem
    {
        const char* label = "";
        VxIcon icon = VxIcon::None;
        const char* tooltip = nullptr;
    };

    // Devolve true se mudou a escolhida.
    bool VertexTab(const char* id, const VxTabItem* items, int count, int& selected, bool iconsOnly = false);

    // ------------------------------------------------------------------
    // Janela e painel
    // ------------------------------------------------------------------
    enum VxWindowFlags : unsigned
    {
        VxWindow_None = 0,
        VxWindow_NoScroll = 1u << 0,
        VxWindow_NoPadding = 1u << 1,
        VxWindow_NoDocking = 1u << 2,
        VxWindow_AutoResize = 1u << 3,
        VxWindow_NoCollapse = 1u << 4,
        VxWindow_MenuBar = 1u << 5,
    };

    // Janela com icone na aba. Uso:
    //   VertexWindow w("Inspetor", "Inspector", VxIcon::Inspector, &aberto);
    //   if (w) { ... }      // o destrutor fecha a janela
    class VertexWindow
    {
    public:
        VertexWindow(const char* title, const char* id, VxIcon icon, bool* open = nullptr, unsigned flags = VxWindow_None,
                     std::uint32_t iconColor = 0);
        ~VertexWindow();
        VertexWindow(const VertexWindow&) = delete;
        VertexWindow& operator=(const VertexWindow&) = delete;
        explicit operator bool() const { return visible; }

    private:
        bool visible = false;
        bool pushedPadding = false;
    };

    // Painel encaixavel do editor (Hierarquia, Inspetor...). O host desenha
    // os abertos, monta o menu Janela e salva quais estao abertos.
    class VertexPanel
    {
    public:
        VertexPanel(std::string id, std::string title, VxIcon icon, unsigned flags = VxWindow_None)
            : id(std::move(id)), title(std::move(title)), icon(icon), flags(flags) {}
        virtual ~VertexPanel() = default;

        const std::string& Id() const { return id; }          // fixo (vai para o arranjo salvo)
        const std::string& Title() const { return title; }    // texto da aba
        VxIcon GetIcon() const { return icon; }
        unsigned Flags() const { return flags; }
        std::string WindowName() const;                       // "     Titulo###Id"

        void SetTitle(const std::string& text) { title = text; }      // ex.: "Console (2 erros)"
        void SetIcon(VxIcon value, std::uint32_t color = 0) { icon = value; iconColor = color; }

        // Aberto/fechado. Pode apontar para um bool de fora (o do EditorApp).
        bool IsOpen() const { return *openRef; }
        void SetOpen(bool value) { *openRef = value; }
        void BindOpenFlag(bool* flag) { openRef = flag ? flag : &ownOpen; }

        bool closable = true;          // pode fechar pelo x da aba
        bool showInWindowMenu = true;
        std::string dockWith;          // na primeira vez, encaixa como aba deste painel (ex.: "Inspector")

        // Abre a janela do painel (sempre chame End depois, mesmo se false).
        bool Begin();
        void End();

        // Conteudo (a janela ja esta aberta).
        virtual void DrawContent() {}
        // Desenha a janela + conteudo se estiver aberto.
        virtual void Draw();

    protected:
        std::string id;
        std::string title;
        VxIcon icon;
        unsigned flags;
        std::uint32_t iconColor = 0;
        bool ownOpen = true;
        bool* openRef = &ownOpen;
    };

    // Painel cujo conteudo e uma funcao (para os paineis do EditorApp).
    // ownsWindow = a funcao chama Begin/End do painel sozinha.
    class VertexFunctionPanel : public VertexPanel
    {
    public:
        VertexFunctionPanel(std::string id, std::string title, VxIcon icon, std::function<void()> content,
                            unsigned flags = VxWindow_None, bool ownsWindow = false)
            : VertexPanel(std::move(id), std::move(title), icon, flags), content(std::move(content)), ownsWindow(ownsWindow) {}
        void DrawContent() override { if (content) content(); }
        void Draw() override
        {
            if (!ownsWindow) { VertexPanel::Draw(); return; }
            if (IsOpen() && content) content();
        }

    private:
        std::function<void()> content;
        bool ownsWindow = false;
    };

    class VertexPanelHost
    {
    public:
        VertexPanel* Add(std::unique_ptr<VertexPanel> panel);
        VertexPanel* Find(const std::string& id) const;
        const std::vector<std::unique_ptr<VertexPanel>>& All() const { return panels; }

        void DrawAll();
        void Focus(const std::string& id);     // abre e traz a aba para a frente
        void SetOpen(const std::string& id, bool open);

        // Quais estao abertos (para as preferencias).
        std::vector<std::pair<std::string, bool>> OpenStates() const;
        void ApplyOpenStates(const std::vector<std::pair<std::string, bool>>& states);

    private:
        std::vector<std::unique_ptr<VertexPanel>> panels;
        std::string focusRequest;
    };

    // ------------------------------------------------------------------
    // Dockspace e arranjos
    // ------------------------------------------------------------------
    struct VxDockLayout
    {
        // Ids dos paineis em cada regiao do arranjo padrao.
        std::vector<std::string> left, center, right, rightBottom, bottom;
        float leftRatio = 0.17f, rightRatio = 0.24f, bottomRatio = 0.30f, rightBottomRatio = 0.34f;
    };

    class VertexDockspace
    {
    public:
        // Desenha o dockspace na area livre da janela. Na primeira vez (ou
        // depois de ResetToDefault) monta o arranjo padrao.
        void Draw(const VertexPanelHost& host, const VxDockLayout& defaults);
        void ResetToDefault() { resetRequested = true; }

        // Texto do arranjo atual (posicoes, tamanhos, abas) e aplicar um salvo.
        static std::string CaptureLayout();
        static void ApplyLayout(const std::string& content);

        bool SaveNamed(VxLayoutStore& store, const std::string& name, std::string* error = nullptr) const;
        bool LoadNamed(const VxLayoutStore& store, const std::string& name);

    private:
        bool resetRequested = false;
        std::string pendingLayout;
        bool hasPending = false;
    };

    // ------------------------------------------------------------------
    // Barra de ferramentas (linha de botoes com icones)
    // ------------------------------------------------------------------
    class VertexToolbar
    {
    public:
        // Barra fixa no topo da janela principal (embaixo do menu) ou dentro de um painel.
        static bool BeginMain(const char* id, float height = 0.0f);
        static void EndMain();
        static void BeginInline(const char* id);
        static void EndInline();

        static bool Button(const char* id, VxIcon icon, const char* tooltip, bool active = false, bool enabled = true,
                           std::uint32_t color = 0);
        // Botao de um comando registrado (icone, dica com atalho, habilitado, marcado).
        static bool Command(VxCommandRegistry& commands, const std::string& commandId, std::uint32_t color = 0);
        static void Separator();
        static void Spacing(float width = 8.0f);
        // Valor arrastavel pequeno ao lado de um botao (ex.: passo do encaixe).
        static bool DragValue(const char* id, float& value, float speed, float min, float max, const char* format, float width = 56.0f);
        static bool Combo(const char* id, int& selected, const char* const* items, int count, float width = 0.0f, VxIcon icon = VxIcon::None);
        static void Label(const char* text, bool muted = true);
        // Empurra o resto da linha para a direita (largura do que vem depois).
        static void AlignRight(float contentWidth);
    };

    // ------------------------------------------------------------------
    // Barra de menus (montada a partir dos comandos)
    // ------------------------------------------------------------------
    class VertexMenuBar
    {
    public:
        // Conteudo extra de um menu (submenus dinamicos: recentes, criar objeto...).
        // position: "before" ou "after" os comandos do menu.
        struct Extra
        {
            std::string menu;
            bool before = false;
            std::function<void()> draw;
            std::function<bool()> enabled;
        };

        // Menus na ordem dada; comandos com menu fora da lista vao no fim.
        // compact = todos dentro de um botao "Menu" (tela estreita / celular).
        static void DrawMenus(VxCommandRegistry& commands, const std::vector<std::string>& order, const std::vector<Extra>& extras, bool compact = false);
        // Um item de comando (para menus montados a mao).
        static bool CommandItem(VxCommandRegistry& commands, const std::string& commandId);
        // Roda os atalhos dos comandos. allowed(cmd) decide (ex.: nao no Play).
        static void ProcessShortcuts(VxCommandRegistry& commands, const std::function<bool(const VxCommand&)>& allowed);
        // Ha uma tecla de atalho apertada agora (para a tela de troca de atalho)?
        static bool CaptureShortcut(VxShortcut& out);
    };

    // ------------------------------------------------------------------
    // Inspetor: componentes e propriedades
    // ------------------------------------------------------------------
    enum VxComponentFlags : unsigned
    {
        VxComponent_None = 0,
        VxComponent_DefaultOpen = 1u << 0,
        VxComponent_Removable = 1u << 1,     // menu com "Remover"
        VxComponent_Resettable = 1u << 2,    // menu com "Voltar ao padrao"
    };

    enum class VxComponentAction { None, Remove, Reset };

    class VertexInspector
    {
    public:
        // Cabecalho de um componente (icone, nome, menu ...). Devolve true se
        // estiver aberto (chame EndComponent so nesse caso). action recebe o
        // que foi escolhido no menu do componente.
        static bool BeginComponent(const char* title, VxIcon icon, unsigned flags = VxComponent_DefaultOpen,
                                   VxComponentAction* action = nullptr);
        static void EndComponent();
        static void Hint(const char* text);   // texto apagado de ajuda
    };

    // Resultado de um campo: mudou agora; comecou a editar; terminou (para o desfazer).
    struct VxEdit
    {
        bool changed = false;
        bool started = false;
        bool finished = false;
        explicit operator bool() const { return changed; }
    };

    // Funcoes que o editor liga para cada campo entrar no desfazer.
    struct VxUndoHooks
    {
        std::function<void(const std::string& label)> begin;   // antes de mudar
        std::function<void()> commit;                           // terminou de mudar
        std::function<void()> cancel;                           // clicou e nao mudou nada
    };

    // Validacao dos valores digitados (sem ImGui: testavel).
    struct VxValidate
    {
        // NaN/infinito viram `fallback`; com min < max, prende no intervalo.
        static float Float(float value, float min, float max, float fallback);
        static int Int(int value, int min, int max);
        static std::string Name(const std::string& text, size_t maxLength = 127);   // sem quebras de linha nem espacos nas pontas
    };

    class VertexProperty
    {
    public:
        static void SetUndoHooks(VxUndoHooks hooks);
        static const VxUndoHooks& GetUndoHooks();

        // Grade de propriedades: nome a esquerda, campo a direita.
        static bool Begin(const char* id, float labelWidth = 0.0f);
        static void End();

        static VxEdit Float(const char* label, float& value, float speed = 0.1f, float min = 0.0f, float max = 0.0f,
                            const char* format = "%.3f", const char* tooltip = nullptr);
        static VxEdit Int(const char* label, int& value, float speed = 1.0f, int min = 0, int max = 0, const char* tooltip = nullptr);
        static VxEdit Slider(const char* label, float& value, float min, float max, const char* format = "%.2f", const char* tooltip = nullptr);
        static VxEdit Vec3(const char* label, float value[3], float speed = 0.1f, const char* format = "%.3f",
                           bool* lock = nullptr, const char* tooltip = nullptr);
        static VxEdit Color(const char* label, float rgb[3], const char* tooltip = nullptr);
        static VxEdit Bool(const char* label, bool& value, const char* tooltip = nullptr);
        static VxEdit Enum(const char* label, int& value, const char* const* names, int count, const char* tooltip = nullptr);
        static VxEdit Text(const char* label, char* buffer, size_t size, const char* tooltip = nullptr);
        // Arquivo do projeto (soltar do Navegador de Conteudo). accept(caminho) decide se serve.
        static VxEdit Asset(const char* label, std::string& path, const std::function<bool(const std::string&)>& accept,
                            VxIcon icon, const char* emptyText = "(nenhum)", const char* tooltip = nullptr);
        // Textura: miniatura + nome + soltar outra imagem + tirar.
        // texture = id da textura na GPU (0 = sem miniatura).
        static VxEdit Texture(const char* label, std::string& path, std::uintptr_t texture,
                              const std::function<bool(const std::string&)>& accept,
                              const char* emptyText = "(arraste uma imagem)", const char* tooltip = nullptr);
        static void ReadOnly(const char* label, const char* text);
    };

    // ------------------------------------------------------------------
    // Imagem interativa (pre-visualizacao 3D, miniaturas grandes)
    // ------------------------------------------------------------------
    struct VxImageInput
    {
        bool hovered = false;
        bool dragging = false;        // botao esquerdo arrastando
        bool panning = false;         // botao do meio/direito arrastando
        bool doubleClicked = false;
        float dragX = 0.0f, dragY = 0.0f;   // pixels movidos neste frame
        float wheel = 0.0f;
        std::string dropped;          // arquivo do navegador solto em cima
        float x = 0.0f, y = 0.0f;     // canto da imagem na tela (pixels)
        float mouseX = 0.0f, mouseY = 0.0f;   // mouse relativo ao canto da imagem
        bool pressed = false;         // botao esquerdo apertado em cima neste frame
        bool released = false;        // botao esquerdo solto neste frame (depois de apertar em cima)
        bool shift = false, ctrl = false;     // teclas seguradas
    };

    // Desenhos por cima do ultimo item (moldura de selecao, alcas, guias).
    // Coordenadas na tela, em pixels.
    class VertexCanvas
    {
    public:
        static void Rect(float x0, float y0, float x1, float y1, std::uint32_t color, float thickness = 1.0f);
        static void FilledRect(float x0, float y0, float x1, float y1, std::uint32_t color, float rounding = 0.0f);
        static void Line(float x0, float y0, float x1, float y1, std::uint32_t color, float thickness = 1.0f);
        static void Text(float x, float y, std::uint32_t color, const char* text);
        static void PushClip(float x0, float y0, float x1, float y1);
        static void PopClip();
        static void SetCursor(int kind);   // 0 seta, 1 mover, 2 redimensionar (diagonal)
        // Reserva um espaco na linha (para desenhar dentro) e devolve o canto na tela.
        static void Reserve(float width, float height, float& outX, float& outY);
        static bool LastHovered();         // o mouse esta em cima do espaco reservado
        static void MousePosition(float& x, float& y);   // na tela
    };

    // Desenha a imagem (texture = id na GPU, de baixo para cima como o
    // OpenGL) e devolve o que o mouse fez nela.
    VxImageInput VertexImageView(const char* id, std::uintptr_t texture, float width, float height, float rounding = 6.0f);

    // ------------------------------------------------------------------
    // Arrumacao simples dentro de um painel
    // ------------------------------------------------------------------
    class VertexLayout
    {
    public:
        static void SameLine(float spacing = -1.0f);
        static float AvailableWidth();
        static float AvailableHeight();
        static float LineHeight();                       // altura de um botao
        static float FramebufferScale();                 // pixels reais por ponto (telas HiDPI)
        static void Text(const char* text, bool muted = false);
        static void TextColored(const char* text, std::uint32_t color);
        static void TextWrapped(const char* text, bool muted = false);
        static void Title(const char* text, VxIcon icon = VxIcon::None);   // texto maior, com icone
        static void Spacing(float height = 6.0f);
        static void NewLine();                           // termina a linha (depois de uma barra inline)
        static void Separator();
        static bool Selectable(const char* label, VxIcon icon = VxIcon::None, bool selected = false, std::uint32_t iconColor = 0);
        static bool BeginChild(const char* id, float height = 0.0f, bool border = false, float width = 0.0f);
        static void EndChild();
        static void PushId(const char* id);
        static void PopId();
        static void Tooltip(const char* text);           // dica do ultimo item (se o mouse estiver em cima)
        static bool ItemDoubleClicked();
        static bool WindowFocused();                     // painel atual (ou filho) tem o foco
        static void SetCursorX(float x);                 // relativo ao painel
        static void Dot(std::uint32_t color, float radius = 4.0f);   // bolinha (ex.: "nao salvo")
    };

    // ------------------------------------------------------------------
    // Avisos, janelas modais e menu de contexto
    // ------------------------------------------------------------------
    class VertexNotification
    {
    public:
        static void Push(const std::string& text, VxNotifyKind kind = VxNotifyKind::Info, float seconds = 4.0f);
        static void Draw(float deltaTime);    // canto inferior direito, acima da barra de status
        static VxNotificationQueue& Queue();
    };

    enum class VxModalResult { None, Ok, Cancel };

    class VertexModal
    {
    public:
        static void Open(const char* id);
        static bool Begin(const char* id, const char* title, float width = 420.0f);
        static void End();
        static void Close();
        // Pergunta pronta: mensagem + dois botoes.
        static VxModalResult Confirm(const char* id, const char* title, const char* message, const char* okLabel = "OK",
                                     const char* cancelLabel = "Cancelar", bool danger = false);
    };

    // Cartao flutuante (sem barra de titulo) preso a um ponto da tela:
    // ofertas como o Smart Setup no canto do viewport. pivot (0..1) diz
    // que ponto do cartao fica no ancora (0.5, 1 = meio de baixo).
    class VertexCard
    {
    public:
        static bool Begin(const char* id, float anchorX, float anchorY, float width, float pivotX = 0.5f, float pivotY = 1.0f);
        static void End();
    };

    class VertexContextMenu
    {
    public:
        static bool BeginItem(const char* id = nullptr);      // botao direito no ultimo item
        static bool BeginWindow(const char* id = nullptr, bool overItems = false);   // botao direito no vazio
        static bool BeginPopup(const char* id);               // aberto por OpenPopup
        static void OpenPopup(const char* id);
        static bool Item(const char* label, VxIcon icon = VxIcon::None, const char* shortcut = nullptr,
                         bool enabled = true, bool checked = false);
        static bool BeginSubmenu(const char* label, VxIcon icon = VxIcon::None, bool enabled = true);
        static void EndSubmenu();
        static void Separator();
        static void End();
    };

    // ------------------------------------------------------------------
    // Navegador de assets: classificacao de arquivos (sem ImGui, testavel)
    // ------------------------------------------------------------------
    enum class VxAssetType { Folder, Model, Texture, Scene, Script, Sound, Prefab, Font, Material, UIScreen, VisualScript, Other };

    class VertexAssetBrowser
    {
    public:
        static VxAssetType Classify(const std::string& path, bool isFolder);
        static const char* TypeName(VxAssetType type);
        static VxIcon TypeIcon(VxAssetType type);
        // Filtros do navegador (0 = todos). Devolve o nome do filtro.
        static int FilterCount();
        static const char* FilterName(int filter);
        static bool PassesFilter(VxAssetType type, int filter);
    };
}
