// Vertex Editor - Editor de UI: monta telas (.vui) de menu e HUD arrastando
// elementos numa previa igual a do jogo.
//
//   [Salvar][Desfazer][Refazer] | [+Texto][+Botao][+Imagem][+Painel][+Barra] | 1280x720 v
//   +------------+---------------------------------+------------------+
//   | Elementos  |   previa (o jogo desenha igual) | Propriedades     |
//   |  Titulo    |   arrastar = mover              |  Nome, Ancora... |
//   |  Jogar     |   canto = redimensionar         |                  |
//   +------------+---------------------------------+------------------+
//
// A previa usa o mesmo DrawUILayout do jogo (Engine/UI/UILayout), num
// RenderTarget proprio; a interface do painel e toda feita com VertexUI.

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"
#include "Core/FileSystem.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        constexpr const char* PanelId = "UIEditor";
        constexpr const char* ConfirmModal = "##uiSalvarAntes";

        struct Resolution { const char* name; float width; float height; };
        const Resolution Resolutions[] = {
            { "1280 x 720 (16:9)", 1280.0f, 720.0f },
            { "1920 x 1080 (16:9)", 1920.0f, 1080.0f },
            { "1024 x 768 (4:3)", 1024.0f, 768.0f },
            { "720 x 1280 (celular em pé)", 720.0f, 1280.0f },
        };

        bool ReadAll(const std::string& path, std::string& out)
        {
            std::ifstream file(ToPath(path), std::ios::binary);
            if (!file) return false;
            std::ostringstream buffer;
            buffer << file.rdbuf();
            out = buffer.str();
            return true;
        }

        bool WriteAll(const std::string& path, const std::string& text)
        {
            std::error_code error;
            fs::create_directories(ToPath(path).parent_path(), error);
            std::ofstream file(ToPath(path), std::ios::binary | std::ios::trunc);
            if (!file) return false;
            file << text;
            return static_cast<bool>(file);
        }

        VxIcon TypeIcon(Vertex::UIElementType type)
        {
            switch (type)
            {
            case Vertex::UIElementType::Panel: return VxIcon::Layout;
            case Vertex::UIElementType::Text: return VxIcon::Font;
            case Vertex::UIElementType::Image: return VxIcon::Image;
            case Vertex::UIElementType::Button: return VxIcon::Hand;
            case Vertex::UIElementType::Bar: return VxIcon::Sliders;
            }
            return VxIcon::File;
        }

        void CopyField(char* buffer, size_t size, const std::string& text)
        {
            const size_t n = std::min(size - 1, text.size());
            std::copy(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(n), buffer);
            buffer[n] = '\0';
        }

        float Snap(float value, bool free)
        {
            return free ? std::round(value) : std::round(value / 4.0f) * 4.0f;
        }

        // Tela nova ja com um exemplo (HUD com pontos e vida).
        Vertex::UILayout StarterLayout()
        {
            Vertex::UILayout layout;

            Vertex::UIElement points;
            points.name = "Pontos";
            points.type = Vertex::UIElementType::Text;
            points.anchor = Vertex::UIAnchor::TopLeft;
            points.x = 24.0f; points.y = 18.0f; points.width = 320.0f; points.height = 44.0f;
            points.text = "Pontos: {pontos}";
            points.textSize = 32.0f;
            layout.elements.push_back(points);

            Vertex::UIElement life;
            life.name = "Vida";
            life.type = Vertex::UIElementType::Bar;
            life.anchor = Vertex::UIAnchor::TopRight;
            life.x = -24.0f; life.y = 22.0f; life.width = 280.0f; life.height = 30.0f;
            life.text = "Vida";
            life.textSize = 20.0f;
            life.color = Vertex::Color(0.35f, 0.85f, 0.45f, 1.0f);
            life.value = "Jogador.vida";
            layout.elements.push_back(life);
            return layout;
        }
    }

    // ---------------------------------------------------------------------
    // Arquivo
    // ---------------------------------------------------------------------

    bool EditorApp::CreateUIAsset(const std::string& folder, std::string* created)
    {
        if (!project.IsOpen())
        {
            return false;
        }

        const std::string base = folder.empty() ? std::string("Telas") : folder;
        std::string relative = base + "/Nova tela.vui";
        std::error_code error;

        for (int n = 2; fs::exists(ToPath(project.ToAbsolute(relative)), error); ++n)
        {
            relative = base + "/Nova tela " + std::to_string(n) + ".vui";
        }

        if (!WriteAll(project.ToAbsolute(relative), StarterLayout().SaveToString()))
        {
            Notify("Não foi possível criar " + relative, VxNotifyKind::Error);
            return false;
        }

        RefreshAssets();
        Notify("Tela criada: " + relative, VxNotifyKind::Success);
        if (created) *created = relative;
        return true;
    }

    bool EditorApp::OpenUIEditor(const std::string& relative)
    {
        if (relative == uiDocPath)
        {
            showUIEditor = true;
            panels.Focus(PanelId);
            return true;
        }

        if (UIEditorDirty())
        {
            uiPendingOpen = relative;   // pergunta antes (janela no painel)
            showUIEditor = true;
            panels.Focus(PanelId);
            VertexModal::Open(ConfirmModal);
            return false;
        }

        OpenUIEditorNow(relative);
        return !uiDocPath.empty();
    }

    void EditorApp::OpenUIEditorNow(const std::string& relative)
    {
        std::string text, error;
        Vertex::UILayout layout;

        if (!ReadAll(project.ToAbsolute(relative), text) || !layout.LoadFromString(text, error))
        {
            Notify("Não foi possível abrir " + relative + (error.empty() ? std::string() : ": " + error), VxNotifyKind::Error);
            return;
        }

        uiDoc = std::move(layout);
        uiDocPath = relative;
        uiDocSavedText = uiDoc.SaveToString();
        uiUndoSteps.clear();
        uiRedoSteps.clear();
        uiSelected = uiDoc.elements.empty() ? -1 : 0;
        uiFieldsFor = -2;
        uiDrag = 0;
        showUIEditor = true;
        panels.Focus(PanelId);
        std::cout << "Editor de UI: " << relative << "\n";
    }

    bool EditorApp::SaveUIEditor()
    {
        if (uiDocPath.empty())
        {
            return false;
        }

        const std::string text = uiDoc.SaveToString();

        if (!WriteAll(project.ToAbsolute(uiDocPath), text))
        {
            Notify("Não foi possível salvar " + uiDocPath, VxNotifyKind::Error);
            return false;
        }

        uiDocSavedText = text;
        Notify("Tela salva: " + FromPath(ToPath(uiDocPath).filename()), VxNotifyKind::Success);
        return true;
    }

    // ---------------------------------------------------------------------
    // Desfazer e edicao
    // ---------------------------------------------------------------------

    void EditorApp::UIEditorRecord(const std::string& label, const std::string& before)
    {
        if (before == uiDoc.SaveToString() && label != "!")
        {
            return;
        }

        uiUndoSteps.push_back({ before, label, uiSelected });
        if (uiUndoSteps.size() > 200) uiUndoSteps.erase(uiUndoSteps.begin());
        uiRedoSteps.clear();
    }

    void EditorApp::UIEditorUndo()
    {
        if (uiUndoSteps.empty()) return;
        UIUndoStep step = uiUndoSteps.back();
        uiUndoSteps.pop_back();
        uiRedoSteps.push_back({ uiDoc.SaveToString(), step.label, uiSelected });
        std::string error;
        uiDoc.LoadFromString(step.text, error);
        uiSelected = std::min(step.selected, static_cast<int>(uiDoc.elements.size()) - 1);
        uiFieldsFor = -2;
    }

    void EditorApp::UIEditorRedo()
    {
        if (uiRedoSteps.empty()) return;
        UIUndoStep step = uiRedoSteps.back();
        uiRedoSteps.pop_back();
        uiUndoSteps.push_back({ uiDoc.SaveToString(), step.label, uiSelected });
        std::string error;
        uiDoc.LoadFromString(step.text, error);
        uiSelected = std::min(step.selected, static_cast<int>(uiDoc.elements.size()) - 1);
        uiFieldsFor = -2;
    }

    void EditorApp::UIEditorAdd(Vertex::UIElementType type)
    {
        const std::string before = uiDoc.SaveToString();
        Vertex::UIElement element;
        element.type = type;
        element.anchor = Vertex::UIAnchor::Center;
        element.name = uiDoc.UniqueName(Vertex::UIElementTypeName(type));

        switch (type)
        {
        case Vertex::UIElementType::Panel:
            element.width = 420.0f; element.height = 300.0f;
            break;
        case Vertex::UIElementType::Text:
            element.width = 360.0f; element.height = 48.0f;
            element.text = "Texto";
            element.align = Vertex::UITextAlign::Center;
            break;
        case Vertex::UIElementType::Image:
            element.width = 160.0f; element.height = 160.0f;
            break;
        case Vertex::UIElementType::Button:
            element.width = 260.0f; element.height = 56.0f;
            element.text = "Botão";
            element.textSize = 26.0f;
            element.align = Vertex::UITextAlign::Center;
            element.background = Vertex::Color(0.14f, 0.16f, 0.23f, 0.92f);
            break;
        case Vertex::UIElementType::Bar:
            element.width = 300.0f; element.height = 28.0f;
            element.color = Vertex::Color(0.35f, 0.85f, 0.45f, 1.0f);
            element.textSize = 20.0f;
            element.value = "Jogador.vida";
            break;
        }

        uiDoc.elements.push_back(element);
        uiSelected = static_cast<int>(uiDoc.elements.size()) - 1;
        uiFieldsFor = -2;
        UIEditorRecord(std::string("Adicionar ") + Vertex::UIElementTypeName(type), before);
    }

    void EditorApp::UIEditorDelete()
    {
        if (uiSelected < 0 || uiSelected >= static_cast<int>(uiDoc.elements.size())) return;
        const std::string before = uiDoc.SaveToString();
        uiDoc.elements.erase(uiDoc.elements.begin() + uiSelected);
        uiSelected = std::min(uiSelected, static_cast<int>(uiDoc.elements.size()) - 1);
        uiFieldsFor = -2;
        UIEditorRecord("Apagar elemento", before);
    }

    void EditorApp::UIEditorDuplicate()
    {
        if (uiSelected < 0 || uiSelected >= static_cast<int>(uiDoc.elements.size())) return;
        const std::string before = uiDoc.SaveToString();
        Vertex::UIElement copy = uiDoc.elements[static_cast<size_t>(uiSelected)];
        copy.name = uiDoc.UniqueName(copy.name);
        copy.x += 16.0f;
        copy.y += 16.0f;
        uiDoc.elements.insert(uiDoc.elements.begin() + uiSelected + 1, copy);
        ++uiSelected;
        uiFieldsFor = -2;
        UIEditorRecord("Duplicar elemento", before);
    }

    // ---------------------------------------------------------------------
    // Previa
    // ---------------------------------------------------------------------

    void EditorApp::RenderUIPreview(int width, int height, float displayWidth, float displayHeight)
    {
        if (width < 8 || height < 8 || !uiTarget.Resize(width, height))
        {
            return;
        }

        if (!uiPreviewReady)
        {
            uiPreviewReady = uiPreviewUI.Initialize();
            if (!uiPreviewReady) return;
        }

        renderer.SetRenderTarget(&uiTarget);
        renderer.BeginFrame(Vertex::Vector3(0.16f, 0.19f, 0.24f));

        // Fundo de "jogo": gradiente e grade a cada 40 px de referencia.
        const float w = static_cast<float>(width);
        const float h = static_cast<float>(height);
        for (int i = 0; i < 16; ++i)
        {
            const float t = static_cast<float>(i) / 16.0f;
            uiPreviewUI.Rect(0.0f, h * t, w, h / 16.0f + 1.0f, Vertex::Color(0.2f + 0.1f * t, 0.26f + 0.08f * t, 0.34f - 0.06f * t, 1.0f));
        }

        const float scale = uiDoc.Scale(w, h);
        const float step = 40.0f * scale;
        if (step > 4.0f)
        {
            for (float x = 0.0f; x < w; x += step) uiPreviewUI.Rect(x, 0.0f, 1.0f, h, Vertex::Color(1, 1, 1, 0.05f));
            for (float y = 0.0f; y < h; y += step) uiPreviewUI.Rect(0.0f, y, w, 1.0f, Vertex::Color(1, 1, 1, 0.05f));
        }

        Vertex::UIDrawContext context;
        context.renderer = &uiPreviewUI;
        context.font = scriptFont.IsValid() ? &scriptFont : nullptr;
        context.editorPreview = true;
        context.loadTexture = [this](const std::string& path) { return assets.LoadTexture(project.ToAbsolute(path), true); };
        // Na previa, {chave} aparece como esta (o valor so existe no jogo).
        context.bindings.text = [](const std::string& key, std::string& out) { out = "{" + key + "}"; return true; };
        Vertex::DrawUILayout(uiDoc, w, h, context);

        uiPreviewUI.Flush(width, height);
        renderer.SetRenderTarget(nullptr);
        (void)displayWidth;
        (void)displayHeight;
    }

    // ---------------------------------------------------------------------
    // Painel
    // ---------------------------------------------------------------------

    void EditorApp::DrawUIEditor()
    {
        VertexPanel* panel = panels.Find(PanelId);
        const bool open = !uiDocPath.empty();
        const bool dirty = UIEditorDirty();

        if (panel)
        {
            panel->SetTitle(open ? "UI: " + FromPath(ToPath(uiDocPath).stem()) + (dirty ? " *" : "") : std::string("Editor de UI"));
            panel->closable = !dirty;
        }

        const bool visible = PanelBegin(PanelId);
        uiPanelFocused = visible && VertexLayout::WindowFocused();

        if (visible)
        {
            if (!open)
            {
                VertexLayout::Spacing(4.0f);
                VertexLayout::Title("Nenhuma tela aberta", VxIcon::Layout);
                VertexLayout::TextWrapped("Telas de UI são menus e HUD feitos sem programar. Dê dois cliques num .vui no Navegador de Conteúdo, "
                                          "escolha uma abaixo ou crie uma nova. Depois arraste a tela para a cena: ela aparece no Play.", true);
                VertexLayout::Spacing(4.0f);

                if (VertexButton("Nova tela", VxButtonStyle::Primary, VxIcon::Plus, project.IsOpen()))
                {
                    std::string created;
                    if (CreateUIAsset(assetFolder.empty() ? std::string("Telas") : assetFolder, &created)) OpenUIEditorNow(created);
                }

                const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;

                if (project.IsOpen() && now - uiFilesTime > 3.0)
                {
                    uiFilesTime = now;
                    uiFiles.clear();
                    std::error_code error;
                    const fs::path root = ToPath(project.ToAbsolute(""));

                    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; it != end && !error;
                         it.increment(error))
                    {
                        if (it->is_regular_file(error) && it->path().extension() == ".vui")
                        {
                            uiFiles.push_back(project.ToRelative(FromPath(it->path())));
                        }
                    }

                    std::sort(uiFiles.begin(), uiFiles.end());
                }

                VertexLayout::Spacing(6.0f);

                for (const std::string& file : uiFiles)
                {
                    if (VertexLayout::Selectable(file.c_str(), VxIcon::Layout)) OpenUIEditorNow(file);
                }
            }
            else
            {
                DrawUIEditorContent();
            }

            // "Salvar antes de abrir outra?"
            if (VertexModal::Begin(ConfirmModal, "Tela com mudanças", 440.0f))
            {
                VertexLayout::TextWrapped(("\"" + FromPath(ToPath(uiDocPath).filename()) + "\" tem mudanças que não foram salvas.").c_str());
                VertexLayout::Spacing(8.0f);

                if (VertexButton("Salvar", VxButtonStyle::Primary, VxIcon::Save))
                {
                    if (SaveUIEditor()) OpenUIEditorNow(uiPendingOpen);
                    uiPendingOpen.clear();
                    VertexModal::Close();
                }

                VertexLayout::SameLine();

                if (VertexButton("Não salvar", VxButtonStyle::Danger))
                {
                    OpenUIEditorNow(uiPendingOpen);
                    uiPendingOpen.clear();
                    VertexModal::Close();
                }

                VertexLayout::SameLine();

                if (VertexButton("Cancelar", VxButtonStyle::Ghost))
                {
                    uiPendingOpen.clear();
                    VertexModal::Close();
                }

                VertexModal::End();
            }
        }

        PanelEnd(PanelId);
    }

    void EditorApp::DrawUIEditorContent()
    {
        uiFrameSnapshot = uiDoc.SaveToString();
        const bool dirty = uiFrameSnapshot != uiDocSavedText;

        // ---- Barra ----
        VertexToolbar::BeginInline("##barraUI");

        if (VertexToolbar::Button("##uiSalvar", VxIcon::Save, "Salvar tela (Ctrl+S com o painel em foco)", false, dirty)) SaveUIEditor();

        const std::string undoTip = uiUndoSteps.empty() ? std::string("Nada para desfazer") : "Desfazer " + uiUndoSteps.back().label + " (Ctrl+Z)";
        const std::string redoTip = uiRedoSteps.empty() ? std::string("Nada para refazer") : "Refazer " + uiRedoSteps.back().label + " (Ctrl+Y)";
        if (VertexToolbar::Button("##uiDesfazer", VxIcon::Undo, undoTip.c_str(), false, !uiUndoSteps.empty())) UIEditorUndo();
        if (VertexToolbar::Button("##uiRefazer", VxIcon::Redo, redoTip.c_str(), false, !uiRedoSteps.empty())) UIEditorRedo();
        VertexToolbar::Separator();

        if (VertexToolbar::Button("##uiTexto", VxIcon::Font, "Adicionar texto", false)) UIEditorAdd(Vertex::UIElementType::Text);
        if (VertexToolbar::Button("##uiBotao", VxIcon::Hand, "Adicionar botão (carregar cena, abrir tela, sair...)", false))
            UIEditorAdd(Vertex::UIElementType::Button);
        if (VertexToolbar::Button("##uiImagem", VxIcon::Image, "Adicionar imagem", false)) UIEditorAdd(Vertex::UIElementType::Image);
        if (VertexToolbar::Button("##uiPainel", VxIcon::Layout, "Adicionar painel (fundo de menu)", false)) UIEditorAdd(Vertex::UIElementType::Panel);
        if (VertexToolbar::Button("##uiBarra", VxIcon::Sliders, "Adicionar barra (vida, energia, progresso)", false))
            UIEditorAdd(Vertex::UIElementType::Bar);
        VertexToolbar::Separator();

        static const char* const resolutionNames[] = { Resolutions[0].name, Resolutions[1].name, Resolutions[2].name, Resolutions[3].name };
        VertexToolbar::Combo("##uiResolucao", uiResolution, resolutionNames, 4, 220.0f, VxIcon::Viewport);
        VertexToolbar::Label("tamanho da prévia");
        VertexToolbar::EndInline();
        VertexLayout::NewLine();

        const float available = VertexLayout::AvailableWidth();
        const float height = std::max(200.0f, VertexLayout::AvailableHeight());
        const float listWidth = std::clamp(available * 0.17f, 150.0f, 230.0f);
        const float propsWidth = std::clamp(available * 0.26f, 250.0f, 340.0f);
        const float canvasWidth = std::max(120.0f, available - listWidth - propsWidth - 16.0f);

        // ---- Elementos ----
        if (VertexLayout::BeginChild("##uiLista", height, true, listWidth))
        {
            VertexLayout::Text("Elementos", true);
            VertexLayout::Spacing(2.0f);

            if (uiDoc.elements.empty())
            {
                VertexLayout::TextWrapped("Tela vazia: use os botões da barra para adicionar.", true);
            }

            // De cima (desenhado por ultimo) para baixo, como camadas.
            for (int i = static_cast<int>(uiDoc.elements.size()) - 1; i >= 0; --i)
            {
                const Vertex::UIElement& element = uiDoc.elements[static_cast<size_t>(i)];
                VertexLayout::PushId(std::to_string(i).c_str());
                const std::string label = element.name + (element.visible ? "" : "  (escondido)");
                if (VertexLayout::Selectable(label.c_str(), TypeIcon(element.type), i == uiSelected, IM_COL32(120, 230, 210, 255)))
                {
                    uiSelected = i;
                }
                VertexLayout::Tooltip(Vertex::UIElementTypeName(element.type));
                VertexLayout::PopId();
            }

            if (uiSelected >= 0)
            {
                VertexLayout::Spacing(8.0f);
                const int count = static_cast<int>(uiDoc.elements.size());

                if (VertexButton("Para cima##uiFrente", VxButtonStyle::Secondary, VxIcon::None, uiSelected < count - 1))
                {
                    const std::string before = uiDoc.SaveToString();
                    std::swap(uiDoc.elements[static_cast<size_t>(uiSelected)], uiDoc.elements[static_cast<size_t>(uiSelected + 1)]);
                    ++uiSelected;
                    UIEditorRecord("Trazer para frente", before);
                }
                VertexLayout::Tooltip("Desenhado por cima dos outros");

                if (VertexButton("Para baixo##uiTras", VxButtonStyle::Secondary, VxIcon::None, uiSelected > 0))
                {
                    const std::string before = uiDoc.SaveToString();
                    std::swap(uiDoc.elements[static_cast<size_t>(uiSelected)], uiDoc.elements[static_cast<size_t>(uiSelected - 1)]);
                    --uiSelected;
                    UIEditorRecord("Mandar para trás", before);
                }

                if (VertexButton("Duplicar##uiDup", VxButtonStyle::Ghost, VxIcon::Copy)) UIEditorDuplicate();
                if (VertexButton("Apagar##uiApagar", VxButtonStyle::Danger, VxIcon::Trash)) UIEditorDelete();
            }
        }
        VertexLayout::EndChild();
        VertexLayout::SameLine();

        // ---- Previa ----
        if (VertexLayout::BeginChild("##uiCanvas", height, false, canvasWidth))
        {
            const Resolution& resolution = Resolutions[std::clamp(uiResolution, 0, 3)];
            const float areaW = VertexLayout::AvailableWidth();
            const float areaH = VertexLayout::AvailableHeight() - VertexLayout::LineHeight() - 6.0f;
            const float fit = std::min(areaW / resolution.width, areaH / resolution.height);
            const float dispW = std::floor(resolution.width * fit);
            const float dispH = std::floor(resolution.height * fit);
            const float pixels = VertexLayout::FramebufferScale();

            RenderUIPreview(static_cast<int>(dispW * pixels), static_cast<int>(dispH * pixels), dispW, dispH);
            const VxImageInput input = VertexImageView("##uiPrevia", uiTarget.GetColorTexture(), dispW, dispH, 4.0f);
            const float s = uiDoc.Scale(dispW, dispH);
            const int count = static_cast<int>(uiDoc.elements.size());

            // Clique: escolhe; no canto do escolhido, redimensiona; arrastar move.
            if (input.pressed)
            {
                const float handle = 10.0f;
                int hit = -1;

                if (uiSelected >= 0 && uiSelected < count)
                {
                    const Vertex::UIRect r = uiDoc.Rect(uiDoc.elements[static_cast<size_t>(uiSelected)], dispW, dispH);
                    if (std::fabs(input.mouseX - (r.x + r.width)) <= handle && std::fabs(input.mouseY - (r.y + r.height)) <= handle)
                    {
                        uiDrag = 2;
                        hit = uiSelected;
                    }
                }

                if (hit < 0)
                {
                    hit = uiDoc.HitTest(input.mouseX, input.mouseY, dispW, dispH, false);
                    uiDrag = hit >= 0 ? 1 : 0;
                }

                uiSelected = hit;

                if (hit >= 0)
                {
                    uiDragStartX = input.mouseX;
                    uiDragStartY = input.mouseY;
                    uiDragStartRect = uiDoc.Rect(uiDoc.elements[static_cast<size_t>(hit)], dispW, dispH);
                    uiDragBefore = uiDoc.SaveToString();
                }
            }

            if (uiDrag != 0 && input.dragging && uiSelected >= 0 && uiSelected < count)
            {
                Vertex::UIElement& element = uiDoc.elements[static_cast<size_t>(uiSelected)];
                const float dx = input.mouseX - uiDragStartX;
                const float dy = input.mouseY - uiDragStartY;

                if (uiDrag == 1)
                {
                    uiDoc.PlaceAt(element, uiDragStartRect.x + dx, uiDragStartRect.y + dy, dispW, dispH);
                    element.x = Snap(element.x, input.shift);
                    element.y = Snap(element.y, input.shift);
                }
                else
                {
                    element.width = std::max(8.0f, Snap((uiDragStartRect.width + dx) / s, input.shift));
                    element.height = std::max(8.0f, Snap((uiDragStartRect.height + dy) / s, input.shift));
                    uiDoc.PlaceAt(element, uiDragStartRect.x, uiDragStartRect.y, dispW, dispH);   // o canto de cima fica
                    element.x = std::round(element.x);
                    element.y = std::round(element.y);
                }

                uiFieldsFor = -2;
            }

            if (uiDrag != 0 && (input.released || !input.dragging))
            {
                UIEditorRecord(uiDrag == 1 ? "Mover" : "Redimensionar", uiDragBefore);
                uiDrag = 0;
            }

            // Moldura do escolhido, alca e a ancora.
            VertexCanvas::PushClip(input.x, input.y, input.x + dispW, input.y + dispH);

            if (input.hovered)
            {
                const int under = uiDoc.HitTest(input.mouseX, input.mouseY, dispW, dispH, false);
                if (under >= 0 && under != uiSelected)
                {
                    const Vertex::UIRect r = uiDoc.Rect(uiDoc.elements[static_cast<size_t>(under)], dispW, dispH);
                    VertexCanvas::Rect(input.x + r.x, input.y + r.y, input.x + r.x + r.width, input.y + r.y + r.height, IM_COL32(255, 255, 255, 70));
                }
            }

            if (uiSelected >= 0 && uiSelected < count)
            {
                const Vertex::UIElement& element = uiDoc.elements[static_cast<size_t>(uiSelected)];
                const Vertex::UIRect r = uiDoc.Rect(element, dispW, dispH);
                const float x0 = input.x + r.x, y0 = input.y + r.y, x1 = x0 + r.width, y1 = y0 + r.height;
                VertexCanvas::Rect(x0, y0, x1, y1, Theme::Accent, 2.0f);
                VertexCanvas::FilledRect(x1 - 5.0f, y1 - 5.0f, x1 + 5.0f, y1 + 5.0f, Theme::Accent, 2.0f);

                // Ancora: ponto da tela onde o elemento esta preso, ligado ao elemento.
                const int a = static_cast<int>(element.anchor);
                const float ax = input.x + dispW * (a % 3) * 0.5f;
                const float ay = input.y + dispH * (a / 3) * 0.5f;
                const float px = x0 + r.width * (a % 3) * 0.5f;
                const float py = y0 + r.height * (a / 3) * 0.5f;
                VertexCanvas::Line(ax, ay, px, py, IM_COL32(255, 200, 80, 160), 1.0f);
                VertexCanvas::FilledRect(ax - 5.0f, ay - 5.0f, ax + 5.0f, ay + 5.0f, IM_COL32(255, 200, 80, 255), 1.0f);

                if (input.hovered && std::fabs(input.mouseX - (r.x + r.width)) <= 10.0f && std::fabs(input.mouseY - (r.y + r.height)) <= 10.0f)
                {
                    VertexCanvas::SetCursor(2);
                }
                else if (uiDrag == 1)
                {
                    VertexCanvas::SetCursor(1);
                }
            }

            VertexCanvas::PopClip();

            if (!input.dropped.empty() && uiSelected >= 0 && uiSelected < count &&
                VertexAssetBrowser::Classify(input.dropped, false) == VxAssetType::Texture)
            {
                const std::string before = uiDoc.SaveToString();
                uiDoc.elements[static_cast<size_t>(uiSelected)].image = input.dropped;
                UIEditorRecord("Imagem", before);
            }

            VertexLayout::Text("Arraste para mover; o quadradinho no canto muda o tamanho (Shift: sem encaixe de 4 px). "
                               "O ponto amarelo é a âncora.", true);
        }
        VertexLayout::EndChild();
        VertexLayout::SameLine();

        // ---- Propriedades ----
        if (VertexLayout::BeginChild("##uiProps", height, true, propsWidth))
        {
            if (uiSelected < 0 || uiSelected >= static_cast<int>(uiDoc.elements.size()))
            {
                VertexLayout::Text("Propriedades", true);
                VertexLayout::TextWrapped("Escolha um elemento na lista ou clique nele na prévia.", true);
                VertexLayout::Spacing(8.0f);
                float reference[3] = { uiDoc.referenceWidth, uiDoc.referenceHeight, 0.0f };
                VertexLayout::Text(("Tela de referência: " + std::to_string(static_cast<int>(reference[0])) + " x " +
                                    std::to_string(static_cast<int>(reference[1]))).c_str(), true);
            }
            else
            {
                Vertex::UIElement& element = uiDoc.elements[static_cast<size_t>(uiSelected)];

                if (uiFieldsFor != uiSelected)
                {
                    CopyField(uiNameField, sizeof(uiNameField), element.name);
                    CopyField(uiTextField, sizeof(uiTextField), element.text);
                    CopyField(uiTargetField, sizeof(uiTargetField), element.target);
                    CopyField(uiValueField, sizeof(uiValueField), element.value);
                    uiFieldsFor = uiSelected;
                }

                VertexLayout::Title(Vertex::UIElementTypeName(element.type), TypeIcon(element.type));

                // Os campos entram no desfazer da tela (nao no da cena).
                VertexProperty::SetUndoHooks(VxUndoHooks{
                    [this](const std::string& label) { UIEditorRecord(label, uiFrameSnapshot); },
                    []() {},
                    [this]() { if (!uiUndoSteps.empty() && uiUndoSteps.back().text == uiDoc.SaveToString()) uiUndoSteps.pop_back(); },
                });

                if (VertexProperty::Begin("##uiCampos", 96.0f))
                {
                    if (VertexProperty::Text("Nome", uiNameField, sizeof(uiNameField), "Usado no Lua: UI.Clicked(\"nome\"), UI.SetText(\"nome\", ...)"))
                    {
                        const std::string name = VxValidate::Name(uiNameField);
                        if (!name.empty()) element.name = name;
                    }

                    static const char* anchorNames[9];
                    for (int i = 0; i < 9; ++i) anchorNames[i] = Vertex::UIAnchorName(static_cast<Vertex::UIAnchor>(i));
                    int anchor = static_cast<int>(element.anchor);

                    if (VertexProperty::Enum("Âncora", anchor, anchorNames, 9, "Ponto da tela onde o elemento fica preso (o HUD no canto certo em qualquer tela)."))
                    {
                        // Troca a ancora sem mexer o elemento de lugar.
                        const Resolution& res = Resolutions[std::clamp(uiResolution, 0, 3)];
                        const Vertex::UIRect rect = uiDoc.Rect(element, res.width, res.height);
                        element.anchor = static_cast<Vertex::UIAnchor>(anchor);
                        uiDoc.PlaceAt(element, rect.x, rect.y, res.width, res.height);
                        element.x = std::round(element.x);
                        element.y = std::round(element.y);
                    }

                    VertexProperty::Float("X", element.x, 1.0f, -10000.0f, 10000.0f, "%.0f", "Saída da âncora para a direita (negativo = esquerda)");
                    VertexProperty::Float("Y", element.y, 1.0f, -10000.0f, 10000.0f, "%.0f", "Saída da âncora para baixo (negativo = cima)");
                    VertexProperty::Float("Largura", element.width, 1.0f, 1.0f, 10000.0f, "%.0f");
                    VertexProperty::Float("Altura", element.height, 1.0f, 1.0f, 10000.0f, "%.0f");
                    VertexProperty::Bool("Visível", element.visible, "Escondido no começo; o Lua pode mostrar depois.");

                    const bool hasText = element.type == Vertex::UIElementType::Text || element.type == Vertex::UIElementType::Button ||
                                         element.type == Vertex::UIElementType::Bar;

                    if (hasText)
                    {
                        if (VertexProperty::Text(element.type == Vertex::UIElementType::Bar ? "Rótulo" : "Texto", uiTextField, sizeof(uiTextField),
                                                 "Valores do jogo entre chaves: {pontos} (Game.data), {Jogador.vida}, {Jogador.velocidade}."))
                        {
                            element.text = uiTextField;
                        }

                        VertexProperty::Float("Tamanho", element.textSize, 0.5f, 4.0f, 400.0f, "%.0f px");

                        if (element.type == Vertex::UIElementType::Text)
                        {
                            static const char* const aligns[] = { "Esquerda", "Centro", "Direita" };
                            int align = static_cast<int>(element.align);
                            if (VertexProperty::Enum("Alinhar", align, aligns, 3)) element.align = static_cast<Vertex::UITextAlign>(align);
                        }
                    }

                    if (element.type != Vertex::UIElementType::Panel)
                    {
                        float rgb[3] = { element.color.r, element.color.g, element.color.b };
                        const char* colorLabel = element.type == Vertex::UIElementType::Image ? "Tinta" : element.type == Vertex::UIElementType::Bar ? "Cheia" : "Cor";
                        if (VertexProperty::Color(colorLabel, rgb)) { element.color.r = rgb[0]; element.color.g = rgb[1]; element.color.b = rgb[2]; }
                        VertexProperty::Slider("Opacidade", element.color.a, 0.0f, 1.0f, "%.2f");
                    }

                    if (element.type == Vertex::UIElementType::Panel || element.type == Vertex::UIElementType::Button ||
                        element.type == Vertex::UIElementType::Bar)
                    {
                        float rgb[3] = { element.background.r, element.background.g, element.background.b };
                        if (VertexProperty::Color(element.type == Vertex::UIElementType::Bar ? "Vazia" : "Fundo", rgb))
                        {
                            element.background.r = rgb[0]; element.background.g = rgb[1]; element.background.b = rgb[2];
                        }
                        VertexProperty::Slider("Opac. fundo", element.background.a, 0.0f, 1.0f, "%.2f");
                    }

                    if (element.type == Vertex::UIElementType::Image)
                    {
                        VertexProperty::Asset("Imagem", element.image,
                                              [](const std::string& path) { return VertexAssetBrowser::Classify(path, false) == VxAssetType::Texture; },
                                              VxIcon::Image, "(arraste uma imagem)");
                    }

                    if (element.type == Vertex::UIElementType::Button)
                    {
                        static const char* actions[6];
                        for (int i = 0; i < 6; ++i) actions[i] = Vertex::UIActionName(static_cast<Vertex::UIAction>(i));
                        int action = static_cast<int>(element.action);
                        if (VertexProperty::Enum("Ação", action, actions, 6, "O que o botão faz no jogo, sem programar.")) element.action = static_cast<Vertex::UIAction>(action);

                        if (element.action == Vertex::UIAction::LoadScene)
                        {
                            VertexProperty::Asset("Cena", element.target,
                                                  [](const std::string& path) { return VertexAssetBrowser::Classify(path, false) == VxAssetType::Scene; },
                                                  VxIcon::Scene, "(arraste uma cena)");
                        }
                        else if (element.action == Vertex::UIAction::OpenScreen)
                        {
                            VertexProperty::Asset("Tela", element.target,
                                                  [](const std::string& path) { return VertexAssetBrowser::Classify(path, false) == VxAssetType::UIScreen; },
                                                  VxIcon::Layout, "(arraste uma tela .vui)");
                        }
                    }

                    if (element.type == Vertex::UIElementType::Bar)
                    {
                        if (VertexProperty::Text("Valor", uiValueField, sizeof(uiValueField),
                                                 "Jogador.vida (vida do objeto Jogador), pontos (Game.data.pontos), Carro.combustivel (propriedade)..."))
                        {
                            element.value = uiValueField;
                        }

                        VertexProperty::Float("Máximo", element.maxValue, 1.0f, 0.001f, 1000000.0f, "%.0f",
                                              "Valor da barra cheia (com .vida, usa a vida máxima do objeto).");
                    }

                    VertexProperty::End();
                }

                InstallSceneUndoHooks();

                if (element.type == Vertex::UIElementType::Button)
                {
                    VertexInspector::Hint(("No Lua: if UI.Clicked(\"" + element.name + "\") then ... end").c_str());
                }
                else if (element.type == Vertex::UIElementType::Text)
                {
                    VertexInspector::Hint("Exemplo: \"Moedas: {moedas}\" mostra Game.data.moedas.");
                }
            }
        }
        VertexLayout::EndChild();
    }

    // ---------------------------------------------------------------------
    // Inspetor: componente Tela de UI
    // ---------------------------------------------------------------------

    void EditorApp::DrawUIScreenInspector(Vertex::GameObject& object)
    {
        if (!object.HasUIScreen())
        {
            return;
        }

        VxComponentAction action = VxComponentAction::None;

        if (VertexInspector::BeginComponent("Tela de UI", VxIcon::Layout, VxComponent_DefaultOpen | VxComponent_Removable, &action))
        {
            std::string path = object.GetUIScreen();

            if (VertexProperty::Begin("##telaUI"))
            {
                if (VertexProperty::Asset("Tela", path,
                                          [](const std::string& p) { return VertexAssetBrowser::Classify(p, false) == VxAssetType::UIScreen; },
                                          VxIcon::Layout, "(arraste uma tela .vui)"))
                {
                    RecordUndo("Trocar tela");
                    object.SetUIScreen(path);
                }

                VertexProperty::End();
            }

            if (VertexButton("Editar tela", VxButtonStyle::Secondary, VxIcon::Pencil)) OpenUIEditor(object.GetUIScreen());
            VertexInspector::Hint("Aparece no Play enquanto o objeto estiver ligado. No Lua: UI.Show/UI.Hide(\"caminho.vui\").");
            VertexInspector::EndComponent();
        }

        if (action == VxComponentAction::Remove)
        {
            RecordUndo("Remover tela de UI");
            object.SetUIScreen(std::string());
        }
    }
}
