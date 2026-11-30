// Vertex Editor - Editor de Material: abre um .vmat, mostra uma
// pre-visualizacao 3D ao vivo (esfera, cubo, plano, cilindro), edita cor,
// texturas, relevo, brilho e transparencia com desfazer proprio, salva no
// arquivo e atualiza na hora os objetos da cena ligados a ele.
//
// A interface usa so os componentes de Framework/VertexUI.h.

#include "EditorApp.h"
#include "EditorTheme.h"

#include "EditorPaths.h"

#include "Core/AssetCache.h"
#include "Scenes/SceneSerializer.h"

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
        constexpr const char* PanelId = "MaterialEditor";

        std::string ReadWholeFile(const fs::path& path)
        {
            std::ifstream in(path, std::ios::binary);

            if (!in)
            {
                return std::string();
            }

            std::stringstream buffer;
            buffer << in.rdbuf();
            return buffer.str();
        }

        std::string FileName(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        std::uintptr_t GpuId(const Texture* texture)
        {
            return texture && texture->IsValid() ? static_cast<std::uintptr_t>(texture->GetID()) : 0;
        }

        bool IsTexturePath(const std::string& path)
        {
            return Vertex::AssetCache::IsTextureFile(path);
        }

        bool IsMaterialPath(const std::string& path)
        {
            return VertexAssetBrowser::Classify(path, false) == VxAssetType::Material;
        }

        // Camera em volta da origem (yaw/pitch em radianos).
        void PlaceOrbitCamera(Vertex::Camera& camera, float yaw, float pitch, float distance)
        {
            const Vertex::Vector3 direction(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
            camera.SetPosition(direction * distance);
            const Vertex::Vector3 forward = direction * -1.0f;
            camera.SetRotation(Vertex::Vector3(std::asin(std::clamp(forward.y, -1.0f, 1.0f)), std::atan2(forward.x, -forward.z), 0.0f));
        }

        // Ceu e luz da pre-visualizacao (no tom do editor).
        void SetupPreviewLook(Vertex::Scene& scene, bool sky)
        {
            const VxPalette& palette = Theme::Palette();
            Vertex::SkySettings& settings = scene.GetSky();
            settings.mode = sky ? Vertex::SkyMode::Gradient : Vertex::SkyMode::Color;
            settings.topColor = Vertex::Vector3(0.10f, 0.22f, 0.42f);
            settings.horizonColor = Vertex::Vector3(0.55f, 0.66f, 0.78f);
            settings.groundColor = Vertex::Vector3(0.12f, 0.12f, 0.13f);
            settings.sunDisk = false;
            settings.reflections = true;
            settings.intensity = 1.0f;
            scene.SetBackgroundColor(Vertex::Vector3(palette.background.r, palette.background.g, palette.background.b));
            scene.SetAmbientColor(Vertex::Vector3(0.32f, 0.36f, 0.42f));

            Vertex::DirectionalLight& sun = scene.GetDirectionalLight();
            sun.SetDirection(Vertex::Vector3(-0.55f, -0.75f, -0.45f));
            sun.SetColor(Vertex::Vector3(1.0f, 0.97f, 0.92f));
            sun.SetIntensity(2.6f);

            scene.GetPostProcess().bloom = true;
            scene.GetPostProcess().antiAliasing = true;
        }
    }

    // =====================================================================
    // Montagem
    // =====================================================================

    void EditorApp::SetupMaterialPreview()
    {
        materialScene.InitializeRenderer(renderer);
        Vertex::GameObject& object = materialScene.CreateGameObject("Previa do material");
        object.SetCastShadows(false);
        materialObject = &object;
        SetMaterialShape(materialShape);
        SetupPreviewLook(materialScene, materialSkyBackground);
    }

    void EditorApp::ShutdownMaterialEditor()
    {
        materialObject = nullptr;
        materialScene.Clear();
        materialScene.ShutdownRenderer(renderer);
        materialTarget.Destroy();
        uiTarget.Destroy();
        if (uiPreviewReady) uiPreviewUI.Shutdown();
        uiPreviewReady = false;

        for (auto& thumb : materialThumbs)
        {
            if (thumb.second) thumb.second->Destroy();
        }

        materialThumbs.clear();
    }

    void EditorApp::SetMaterialShape(int shape)
    {
        materialShape = std::clamp(shape, 0, 3);

        if (!materialObject)
        {
            return;
        }

        switch (materialShape)
        {
        case 1: materialObject->SetPrimitive(Vertex::MeshSource::Cube()); break;
        case 2: materialObject->SetPrimitive(Vertex::MeshSource::Plane(1.6f)); break;
        case 3: materialObject->SetPrimitive(Vertex::MeshSource::Cylinder(48)); break;
        default: materialObject->SetPrimitive(Vertex::MeshSource::Sphere(64, 32)); break;
        }

        // Enquadra pelo tamanho da malha.
        float radius = 0.5f;

        if (const Vertex::Mesh* mesh = materialObject->GetMesh())
        {
            for (const Vertex::Vertex& vertex : mesh->GetVertices())
            {
                radius = std::max(radius, vertex.position.Length());
            }
        }

        materialObject->GetTransform().SetRotation(Vertex::Vector3(0.0f, 0.0f, 0.0f));
        materialDistance = radius * 2.7f;

        if (materialShape == 2 && materialPitch < 0.6f)
        {
            materialPitch = 0.75f;   // plano: olhar mais de cima
        }
    }

    // =====================================================================
    // Abrir, salvar, fechar
    // =====================================================================

    bool EditorApp::OpenMaterialEditor(const std::string& relativePath)
    {
        if (materialObject && materialDoc.IsOpen() && materialDoc.Path() != relativePath && materialDoc.IsDirty(materialObject->GetMaterial()))
        {
            materialPendingOpen = relativePath;   // pergunta antes (salvar / descartar)
            showMaterialEditor = true;
            panels.Focus(PanelId);
            return false;
        }

        return OpenMaterialNow(relativePath);
    }

    bool EditorApp::OpenMaterialNow(const std::string& relativePath)
    {
        if (!materialObject)
        {
            return false;
        }

        const std::string text = ReadWholeFile(ToPath(project.ToAbsolute(relativePath)));

        if (text.empty() || !materialDoc.Open(relativePath, text, materialObject->GetMaterial(), assets))
        {
            Notify("Não foi possível abrir o material " + FileName(relativePath), VxNotifyKind::Error);
            return false;
        }

        materialLastSynced = materialDoc.SavedText();
        materialCommitPending = false;
        materialPendingOpen.clear();
        showMaterialEditor = true;
        panels.Focus(PanelId);
        previewAsset = relativePath;
        return true;
    }

    bool EditorApp::SaveMaterialEditor()
    {
        if (!materialObject || !materialDoc.IsOpen())
        {
            return false;
        }

        const Vertex::Material& material = materialObject->GetMaterial();
        const fs::path destination = ToPath(project.ToAbsolute(materialDoc.Path()));
        std::error_code error;
        fs::create_directories(destination.parent_path(), error);
        std::ofstream out(destination, std::ios::binary);

        if (!out)
        {
            Notify("Não foi possível gravar " + materialDoc.Path(), VxNotifyKind::Error);
            return false;
        }

        out << MaterialDocument::Serialize(material);
        out.close();

        if (!out)
        {
            Notify("Erro ao gravar " + materialDoc.Path(), VxNotifyKind::Error);
            return false;
        }

        materialDoc.MarkSaved(material);
        ForgetMaterialThumbnail(materialDoc.Path());

        // Os objetos ligados ja mostram estes valores; a cena precisa ser salva
        // para guardar a copia (o jogo exportado le a copia da cena).
        const int users = SyncMaterialUsers(scene, materialDoc.Path(), material);
        materialLastSynced = materialDoc.SavedText();

        if (users > 0 && !IsPlaying())
        {
            MarkDirty();
        }

        Notify("Material salvo: " + FileName(materialDoc.Path()) + (users > 0 ? " (" + std::to_string(users) + " objetos atualizados)" : std::string()),
               VxNotifyKind::Success);
        return true;
    }

    void EditorApp::CloseMaterialEditor(bool discard)
    {
        if (materialObject && materialDoc.IsOpen() && discard && materialDoc.IsDirty(materialObject->GetMaterial()))
        {
            // Os objetos da cena voltam ao que esta no arquivo.
            materialDoc.Revert(materialObject->GetMaterial(), assets);
            SyncMaterialUsers(scene, materialDoc.Path(), materialObject->GetMaterial());
        }

        materialDoc.Close();
        materialLastSynced.clear();
        materialCommitPending = false;
    }

    void EditorApp::MaterialUndo()
    {
        if (materialObject && materialDoc.Undo(materialObject->GetMaterial(), assets))
        {
            SyncMaterialPreviewToScene(true);
        }
    }

    void EditorApp::MaterialRedo()
    {
        if (materialObject && materialDoc.Redo(materialObject->GetMaterial(), assets))
        {
            SyncMaterialPreviewToScene(true);
        }
    }

    // Mudou algo no material de trabalho: os objetos ligados mudam junto.
    void EditorApp::SyncMaterialPreviewToScene(bool force)
    {
        if (!materialObject || !materialDoc.IsOpen() || IsPlaying())
        {
            return;
        }

        const std::string current = MaterialDocument::Serialize(materialObject->GetMaterial());

        if (!force && current == materialLastSynced)
        {
            return;
        }

        SyncMaterialUsers(scene, materialDoc.Path(), materialObject->GetMaterial());
        materialLastSynced = current;
    }

    int EditorApp::RefreshLinkedMaterials()
    {
        // Cada .vmat usado e lido uma vez; so conta quem mudou de verdade.
        std::unordered_map<std::string, std::string> texts;
        int changed = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (!object || object->GetMaterial().GetAssetSource().empty())
            {
                continue;
            }

            const std::string path = object->GetMaterial().GetAssetSource();
            auto found = texts.find(path);

            if (found == texts.end())
            {
                found = texts.emplace(path, ReadWholeFile(ToPath(project.ToAbsolute(path)))).first;
            }

            if (found->second.empty())
            {
                std::cout << "Aviso: material " << path << " nao encontrado; " << object->GetName() << " fica com a copia da cena.\n";
                continue;
            }

            const std::string before = MaterialDocument::Serialize(object->GetMaterial());

            if (Vertex::SceneSerializer::LoadMaterialInto(object->GetMaterial(), found->second, assets, path))
            {
                object->GetMaterial().SetAssetSource(path);

                if (MaterialDocument::Serialize(object->GetMaterial()) != before)
                {
                    ++changed;
                }
            }
            else
            {
                object->GetMaterial().SetAssetSource(path);
            }
        }

        // O que esta aberto (talvez sem salvar) continua valendo na cena.
        SyncMaterialPreviewToScene(true);
        return changed;
    }

    bool EditorApp::CreateMaterialAsset(const std::string& folder, std::string* createdPath)
    {
        const fs::path base = ToPath(project.ToAbsolute(folder.empty() ? std::string("Assets") : folder));
        std::error_code error;
        fs::create_directories(base, error);
        fs::path destination = base / "M_Novo.vmat";

        for (int i = 2; fs::exists(destination, error) && i < 1000; ++i)
        {
            destination = base / ToPath("M_Novo " + std::to_string(i) + ".vmat");
        }

        Vertex::Material fresh;
        fresh.SetBaseColor(Vertex::Vector3(0.8f, 0.8f, 0.8f));
        std::ofstream out(destination, std::ios::binary);

        if (!out)
        {
            Notify("Não foi possível criar o material", VxNotifyKind::Error);
            return false;
        }

        out << MaterialDocument::Serialize(fresh);
        out.close();
        RefreshAssets();
        materialFilesTime = -100.0;

        const std::string relative = project.ToRelative(FromPath(destination));
        if (createdPath) *createdPath = relative;
        Notify("Material criado: " + FromPath(destination.filename()), VxNotifyKind::Success);
        return true;
    }

    void EditorApp::ApplyMaterialTextureSlot(int slot, const std::string& path)
    {
        if (!materialObject)
        {
            return;
        }

        Vertex::Material& material = materialObject->GetMaterial();
        Vertex::MaterialSurface& surface = material.GetSurface();
        const bool srgb = slot == 0 || slot == 3;   // cor e brilho; relevo e metal/aspereza sao "dados"
        Texture* texture = path.empty() ? nullptr : assets.LoadTexture(path, srgb);

        if (!path.empty() && !texture)
        {
            Notify("Não foi possível carregar " + FileName(path), VxNotifyKind::Error);
            return;
        }

        switch (slot)
        {
        case 0:
            material.SetTexture(texture);
            material.SetTextureSource(path);
            break;
        case 1: surface.normalMap = Vertex::MaterialMap{ texture, path }; break;
        case 2: surface.metalRoughMap = Vertex::MaterialMap{ texture, path }; break;
        case 3: surface.emissionMap = Vertex::MaterialMap{ texture, path }; break;
        default: break;
        }
    }

    // Arquivo (ou pasta) renomeado/movido no navegador.
    void EditorApp::OnAssetMoved(const std::string& oldPath, const std::string& newPath)
    {
        if (oldPath.empty() || oldPath == newPath)
        {
            return;
        }

        auto moved = [&](const std::string& path, std::string& out)
        {
            if (path == oldPath) { out = newPath; return true; }
            if (path.size() > oldPath.size() && path.compare(0, oldPath.size(), oldPath) == 0 && path[oldPath.size()] == '/')
            {
                out = newPath + path.substr(oldPath.size());
                return true;
            }
            return false;
        };

        int relinked = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);
            std::string target;

            if (object && moved(object->GetMaterial().GetAssetSource(), target))
            {
                object->GetMaterial().SetAssetSource(target);
                ++relinked;
            }
        }

        std::string docTarget;
        if (materialDoc.IsOpen() && moved(materialDoc.Path(), docTarget)) materialDoc.SetPath(docTarget);

        for (auto it = materialThumbs.begin(); it != materialThumbs.end();)
        {
            std::string target;
            if (moved(it->first, target)) { if (it->second) it->second->Destroy(); it = materialThumbs.erase(it); }
            else ++it;
        }

        materialFilesTime = -100.0;

        if (relinked > 0 && !IsPlaying())
        {
            MarkDirty();
            std::cout << relinked << " objeto(s) passaram a usar " << newPath << "\n";
        }
    }

    void EditorApp::OnAssetDeleted(const std::string& path)
    {
        auto inside = [&](const std::string& candidate)
        {
            return candidate == path || (candidate.size() > path.size() && candidate.compare(0, path.size(), path) == 0 && candidate[path.size()] == '/');
        };

        if (materialDoc.IsOpen() && inside(materialDoc.Path()))
        {
            materialDoc.Close();
            materialLastSynced.clear();
        }

        // Os objetos ficam com a copia dos valores, mas sem ligacao.
        int unlinked = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && !object->GetMaterial().GetAssetSource().empty() && inside(object->GetMaterial().GetAssetSource()))
            {
                object->GetMaterial().SetAssetSource(std::string());
                ++unlinked;
            }
        }

        for (auto it = materialThumbs.begin(); it != materialThumbs.end();)
        {
            if (inside(it->first)) { if (it->second) it->second->Destroy(); it = materialThumbs.erase(it); }
            else ++it;
        }

        materialFilesTime = -100.0;

        if (unlinked > 0 && !IsPlaying())
        {
            MarkDirty();
        }
    }

    // =====================================================================
    // Desfazer: os campos do painel entram no desfazer do material
    // =====================================================================

    void EditorApp::InstallMaterialUndoHooks()
    {
        VertexProperty::SetUndoHooks(VxUndoHooks{
            [this](const std::string& label)
            {
                if (materialObject) materialDoc.BeginEdit(materialObject->GetMaterial(), label);
            },
            // O valor e aplicado depois do campo (ex.: carregar a textura):
            // o registro e feito no fim do quadro.
            [this]() { materialCommitPending = true; },
            [this]() { materialDoc.CancelEdit(); },
        });
    }

    void EditorApp::InstallSceneUndoHooks()
    {
        VertexProperty::SetUndoHooks(VxUndoHooks{
            [this](const std::string& label) { BeginEdit(label); },
            [this]() { CommitEdit(); },
            [this]() { editPending = false; },
        });
    }

    // =====================================================================
    // Pre-visualizacao e miniaturas
    // =====================================================================

    void EditorApp::RenderMaterialPreview(int size)
    {
        if (!materialObject || size < 8 || !materialTarget.Resize(size, size))
        {
            return;
        }

        Vertex::Camera camera = materialScene.GetCamera();
        camera.SetAspectRatio(1.0f);
        PlaceOrbitCamera(camera, materialYaw, materialPitch, materialDistance);
        materialScene.SetCamera(camera);
        materialScene.SetShadowArea(Vertex::Vector3(0.0f, 0.0f, 0.0f), 2.0f);
        SetupPreviewLook(materialScene, materialSkyBackground);

        renderer.SetRenderTarget(&materialTarget);
        renderer.BeginFrame(materialScene.GetBackgroundColor());
        materialScene.Render(renderer);
        renderer.SetRenderTarget(nullptr);
    }

    const Vertex::RenderTarget* EditorApp::MaterialThumbnail(const std::string& relativePath)
    {
        const auto found = materialThumbs.find(relativePath);

        if (found != materialThumbs.end())
        {
            return found->second.get();
        }

        if (thumbsThisFrame >= 1)
        {
            return nullptr;   // uma por quadro (pasta cheia nao trava)
        }

        ++thumbsThisFrame;
        std::unique_ptr<Vertex::RenderTarget> target;
        const std::string text = ReadWholeFile(ToPath(project.ToAbsolute(relativePath)));

        if (!text.empty())
        {
            thumbScene.Clear();
            Vertex::GameObject& ball = thumbScene.CreateGameObject("miniatura");
            ball.SetPrimitive(Vertex::MeshSource::Sphere(48, 24));
            ball.SetCastShadows(false);
            float radius = 0.5f;

            if (const Vertex::Mesh* mesh = ball.GetMesh())
            {
                for (const Vertex::Vertex& vertex : mesh->GetVertices()) radius = std::max(radius, vertex.position.Length());
            }

            if (Vertex::SceneSerializer::LoadMaterialInto(ball.GetMaterial(), text, assets, relativePath))
            {
                target = std::make_unique<Vertex::RenderTarget>();

                if (target->Resize(128, 128))
                {
                    SetupPreviewLook(thumbScene, true);
                    Vertex::Camera camera = thumbScene.GetCamera();
                    camera.SetAspectRatio(1.0f);
                    PlaceOrbitCamera(camera, 0.6f, 0.35f, radius * 2.75f);
                    thumbScene.SetCamera(camera);

                    renderer.SetRenderTarget(target.get());
                    renderer.BeginFrame(thumbScene.GetBackgroundColor());
                    thumbScene.Render(renderer);
                    renderer.SetRenderTarget(nullptr);
                }
                else
                {
                    target.reset();
                }
            }

            thumbScene.Clear();
            // A cena de miniaturas tambem desenha modelos: volta ao padrao.
            thumbScene.GetSky() = Vertex::SkySettings();
        }

        const Vertex::RenderTarget* result = target.get();
        materialThumbs[relativePath] = std::move(target);
        return result;
    }

    void EditorApp::ForgetMaterialThumbnail(const std::string& relativePath)
    {
        const auto found = materialThumbs.find(relativePath);

        if (found != materialThumbs.end())
        {
            if (found->second) found->second->Destroy();
            materialThumbs.erase(found);
        }
    }

    // =====================================================================
    // Painel
    // =====================================================================

    void EditorApp::DrawMaterialEditor()
    {
        VertexPanel* panel = panels.Find(PanelId);
        const bool open = materialObject && materialDoc.IsOpen();
        const bool dirty = open && materialDoc.IsDirty(materialObject->GetMaterial());

        if (panel)
        {
            panel->SetTitle(open ? "Material: " + materialDoc.Name() + (dirty ? " *" : "") : std::string("Editor de Material"));
            panel->closable = !dirty;   // com mudancas: salvar ou descartar antes de fechar
        }

        const bool visible = PanelBegin(PanelId);
        materialPanelFocused = visible && VertexLayout::WindowFocused();

        if (visible)
        {
            if (!open)
            {
                // ---- Nenhum material aberto: lista os do projeto ----
                VertexLayout::Spacing(4.0f);
                VertexLayout::Title("Nenhum material aberto", VxIcon::Material);
                VertexLayout::TextWrapped("Dê dois cliques num .vmat no Navegador de Conteúdo, escolha um abaixo ou crie um novo.", true);
                VertexLayout::Spacing(4.0f);

                if (VertexButton("Novo material", VxButtonStyle::Primary, VxIcon::Plus, project.IsOpen()))
                {
                    std::string created;
                    if (CreateMaterialAsset(assetFolder.empty() ? std::string("Assets/Materials") : assetFolder, &created)) OpenMaterialNow(created);
                }

                const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;

                if (project.IsOpen() && now - materialFilesTime > 3.0)
                {
                    materialFilesTime = now;
                    materialFiles.clear();
                    std::error_code error;
                    const fs::path root = ToPath(project.ToAbsolute(""));

                    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; it != end && !error;
                         it.increment(error))
                    {
                        if (it->is_directory(error) && IsIgnoredFolder(FromPath(it->path().filename())))
                        {
                            it.disable_recursion_pending();
                            continue;
                        }

                        if (it->path().extension() == ".vmat")
                        {
                            materialFiles.push_back(project.ToRelative(FromPath(it->path())));
                        }
                    }

                    std::sort(materialFiles.begin(), materialFiles.end());
                }

                VertexLayout::Spacing(6.0f);
                VertexLayout::Separator();

                if (materialFiles.empty())
                {
                    VertexLayout::Text("Este projeto ainda não tem materiais (.vmat).", true);
                }

                for (const std::string& file : materialFiles)
                {
                    if (VertexLayout::Selectable(file.c_str(), VxIcon::Material, false, 0xFFAA78FFu))
                    {
                        OpenMaterialNow(file);
                    }
                }
            }
            else
            {
                DrawMaterialEditorContent(dirty);
            }
        }

        PanelEnd(PanelId);

        // ---- Abrir outro com mudancas pendentes ----
        if (!materialPendingOpen.empty())
        {
            VertexModal::Open("##materialPendente");
        }

        if (VertexModal::Begin("##materialPendente", "Material com mudanças", 440.0f))
        {
            const std::string message = "\"" + materialDoc.Name() + "\" tem mudanças que não foram salvas.";
            VertexLayout::TextWrapped(message.c_str());
            VertexLayout::Spacing(8.0f);

            if (VertexButton("Salvar e abrir", VxButtonStyle::Primary, VxIcon::Save, true, 130.0f))
            {
                const std::string next = materialPendingOpen;
                materialPendingOpen.clear();
                if (SaveMaterialEditor()) OpenMaterialNow(next);
                VertexModal::Close();
            }

            VertexLayout::SameLine();

            if (VertexButton("Descartar", VxButtonStyle::Danger, VxIcon::None, true, 110.0f))
            {
                const std::string next = materialPendingOpen;
                materialPendingOpen.clear();
                CloseMaterialEditor(true);
                OpenMaterialNow(next);
                VertexModal::Close();
            }

            VertexLayout::SameLine();

            if (VertexButton("Cancelar", VxButtonStyle::Secondary, VxIcon::None, true, 100.0f))
            {
                materialPendingOpen.clear();
                VertexModal::Close();
            }

            VertexModal::End();
        }
    }

    void EditorApp::DrawMaterialEditorContent(bool dirty)
    {
        Vertex::Material& material = materialObject->GetMaterial();
        Vertex::MaterialSurface& surface = material.GetSurface();

        // ---- Barra ----
        VertexToolbar::BeginInline("##barraMaterial");

        if (VertexToolbar::Button("##matSalvar", VxIcon::Save, "Salvar material (Ctrl+S com o painel em foco)", false, dirty))
        {
            SaveMaterialEditor();
        }

        const std::string undoTip = materialDoc.CanUndo() ? "Desfazer " + materialDoc.UndoLabel() + " (Ctrl+Z)" : std::string("Nada para desfazer");
        const std::string redoTip = materialDoc.CanRedo() ? "Refazer " + materialDoc.RedoLabel() + " (Ctrl+Y)" : std::string("Nada para refazer");

        if (VertexToolbar::Button("##matDesfazer", VxIcon::Undo, undoTip.c_str(), false, materialDoc.CanUndo())) MaterialUndo();
        if (VertexToolbar::Button("##matRefazer", VxIcon::Redo, redoTip.c_str(), false, materialDoc.CanRedo())) MaterialRedo();

        VertexToolbar::Separator();

        if (VertexToolbar::Button("##matDescartar", VxIcon::ArrowLeft, "Descartar mudanças (voltar ao arquivo)", false, dirty))
        {
            if (materialDoc.Revert(material, assets)) SyncMaterialPreviewToScene(true);
        }

        const std::vector<Vertex::GameObject*> selected = SelectedObjects();
        int withMesh = 0;
        for (Vertex::GameObject* object : selected) if (object && object->HasMesh()) ++withMesh;

        if (VertexToolbar::Button("##matAplicar", VxIcon::Material, "Aplicar nos objetos selecionados (ficam ligados a este material)", false,
                                  withMesh > 0 && !IsPlaying()))
        {
            RecordUndo("Material " + materialDoc.Name());

            for (Vertex::GameObject* object : selected)
            {
                if (!object || !object->HasMesh()) continue;
                object->GetMaterial().SetAssetSource(materialDoc.Path());
            }

            SyncMaterialUsers(scene, materialDoc.Path(), material);
            MarkDirty();
            Notify("Material " + materialDoc.Name() + " aplicado em " + std::to_string(withMesh) + " objeto(s)", VxNotifyKind::Success);
        }

        if (VertexToolbar::Button("##matMostrar", VxIcon::FolderOpen, "Mostrar no Navegador de Conteúdo"))
        {
            const fs::path folder = ToPath(materialDoc.Path()).parent_path();
            OpenAssetFolder(FromPath(folder));
            previewAsset = materialDoc.Path();
            panels.Focus("Assets");
        }

        VertexToolbar::AlignRight(VertexLayout::LineHeight());

        if (VertexToolbar::Button("##matFechar", VxIcon::Error, dirty ? "Fechar (descarta as mudanças)" : "Fechar o material"))
        {
            CloseMaterialEditor(true);
            VertexToolbar::EndInline();
            return;
        }

        VertexToolbar::EndInline();
        VertexLayout::NewLine();

        // ---- Cabecalho: nome, estado e quem usa ----
        VertexLayout::Title(materialDoc.Name().c_str(), VxIcon::Material);

        if (dirty)
        {
            VertexLayout::SameLine(8.0f);
            VertexLayout::Dot(Theme::Color(Theme::Palette().warning));
            VertexLayout::Tooltip("Mudanças não salvas");
        }

        VertexLayout::Text(materialDoc.Path().c_str(), true);

        const int users = CountMaterialUsers(scene, materialDoc.Path());

        if (users > 0)
        {
            const std::string usedBy = "Usado por " + std::to_string(users) + (users == 1 ? " objeto nesta cena" : " objetos nesta cena");
            VertexLayout::Text(usedBy.c_str(), true);
            VertexLayout::SameLine();

            if (VertexButton("Selecionar##usuarios", VxButtonStyle::Ghost, VxIcon::Hierarchy))
            {
                bool first = true;

                for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                {
                    Vertex::GameObject* object = scene.GetGameObject(i);
                    if (!object || object->GetMaterial().GetAssetSource() != materialDoc.Path()) continue;
                    if (first) Select(object); else AddToSelection(object);
                    first = false;
                }
            }
        }
        else
        {
            VertexLayout::Text("Nenhum objeto desta cena usa este material.", true);
        }

        VertexLayout::Spacing(4.0f);

        // ---- Pre-visualizacao ----
        const float width = std::max(64.0f, std::min(VertexLayout::AvailableWidth(), 420.0f));
        const float scale = VertexLayout::FramebufferScale();
        RenderMaterialPreview(static_cast<int>(width * scale));

        const float left = (VertexLayout::AvailableWidth() - width) * 0.5f;
        if (left > 0.0f) VertexLayout::SetCursorX(left + 8.0f);

        const VxImageInput input = VertexImageView("##previaMaterial", materialTarget.GetColorTexture(), width, width);
        materialPreviewX = input.x;
        materialPreviewY = input.y;
        materialPreviewSize = width;

        if (input.dragging)
        {
            materialYaw -= input.dragX * 0.01f;
            materialPitch = std::clamp(materialPitch + input.dragY * 0.01f, -1.45f, 1.45f);
        }
        else if (materialAutoRotate)
        {
            materialYaw += frameDelta * 0.35f;
        }

        if (input.wheel != 0.0f)
        {
            materialDistance = std::clamp(materialDistance * (input.wheel > 0.0f ? 0.9f : 1.1f), 0.8f, 8.0f);
        }

        if (input.doubleClicked)
        {
            materialYaw = 0.65f;
            materialPitch = 0.38f;
            SetMaterialShape(materialShape);
        }

        if (!input.dropped.empty())
        {
            if (IsTexturePath(input.dropped))
            {
                materialDoc.BeginEdit(material, "Textura");
                ApplyMaterialTextureSlot(0, input.dropped);
                materialCommitPending = true;
            }
            else if (IsMaterialPath(input.dropped))
            {
                OpenMaterialEditor(input.dropped);
                return;
            }
        }

        if (input.hovered && !input.dragging)
        {
            VertexLayout::Tooltip("Arraste para girar · roda do mouse aproxima · 2 cliques volta\nSolte uma imagem para usar como textura");
        }

        const VxTabItem shapes[] = {
            { "Esfera", VxIcon::Sphere, "Esfera" },
            { "Cubo", VxIcon::Cube, "Cubo" },
            { "Plano", VxIcon::Plane, "Plano" },
            { "Cilindro", VxIcon::Cylinder, "Cilindro" },
        };

        int shape = materialShape;
        if (VertexTab("##formaPrevia", shapes, 4, shape, true)) SetMaterialShape(shape);

        VertexLayout::SameLine(8.0f);
        if (VertexIconButton("##girarPrevia", VxIcon::Rotate, "Girar sozinho", materialAutoRotate)) materialAutoRotate = !materialAutoRotate;
        VertexLayout::SameLine(4.0f);
        if (VertexIconButton("##ceuPrevia", VxIcon::Sky, "Fundo com céu (reflexos)", materialSkyBackground)) materialSkyBackground = !materialSkyBackground;

        VertexLayout::Spacing(6.0f);

        // ---- Propriedades (desfazer do material) ----
        InstallMaterialUndoHooks();

        auto accept = [](const std::string& path) { return IsTexturePath(path); };

        if (VertexInspector::BeginComponent("Superfície", VxIcon::Material))
        {
            if (VertexProperty::Begin("##superficie"))
            {
                Vertex::Vector3 color = material.GetBaseColor();
                if (VertexProperty::Color("Cor", &color.x, "Cor base (multiplica a textura)")) material.SetBaseColor(color);

                float metallic = material.GetMetallic();
                if (VertexProperty::Slider("Metálico", metallic, 0.0f, 1.0f, "%.2f", "0 = plástico, pedra, madeira · 1 = metal")) material.SetMetallic(metallic);

                float roughness = material.GetRoughness();
                if (VertexProperty::Slider("Rugosidade", roughness, 0.0f, 1.0f, "%.2f", "0 = espelho, liso · 1 = fosco")) material.SetRoughness(roughness);

                std::string texture = material.GetTextureSource();
                if (VertexProperty::Texture("Textura", texture, GpuId(material.GetTexture()), accept)) ApplyMaterialTextureSlot(0, texture);

                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        if (VertexInspector::BeginComponent("Relevo", VxIcon::Terrain, surface.normalMap.IsSet() || surface.metalRoughMap.IsSet() ? VxComponent_DefaultOpen : 0u))
        {
            if (VertexProperty::Begin("##relevo"))
            {
                std::string normal = surface.normalMap.source;
                if (VertexProperty::Texture("Normal map", normal, GpuId(surface.normalMap.texture), accept, "(arraste uma imagem)",
                                            "Imagem azulada que dá relevo sem mais polígonos (formato OpenGL/glTF)"))
                {
                    ApplyMaterialTextureSlot(1, normal);
                }

                if (surface.normalMap.IsSet())
                {
                    VertexProperty::Slider("Força do relevo", surface.normalStrength, 0.0f, 3.0f);
                }

                std::string metalRough = surface.metalRoughMap.source;
                if (VertexProperty::Texture("Metal/aspereza", metalRough, GpuId(surface.metalRoughMap.texture), accept, "(arraste uma imagem)",
                                            "Padrão glTF: verde = aspereza, azul = metal"))
                {
                    ApplyMaterialTextureSlot(2, metalRough);
                }

                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        const bool glows = !(surface.emissionColor == Vertex::Vector3(0.0f, 0.0f, 0.0f)) || surface.emissionMap.IsSet();

        if (VertexInspector::BeginComponent("Brilho próprio", VxIcon::Light, glows ? VxComponent_DefaultOpen : 0u))
        {
            if (VertexProperty::Begin("##brilho"))
            {
                VertexProperty::Color("Cor do brilho", &surface.emissionColor.x, "Preto = não brilha");
                VertexProperty::Float("Força", surface.emissionStrength, 0.05f, 0.0f, 100.0f, "%.2f", "Acima de 1 \"vaza\" luz com o bloom (neon, lava, telas)");

                std::string emission = surface.emissionMap.source;
                if (VertexProperty::Texture("Onde brilha", emission, GpuId(surface.emissionMap.texture), accept)) ApplyMaterialTextureSlot(3, emission);

                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        if (VertexInspector::BeginComponent("Transparência", VxIcon::Eye, surface.alphaMode != Vertex::AlphaMode::Opaque || surface.doubleSided ? VxComponent_DefaultOpen : 0u))
        {
            if (VertexProperty::Begin("##transparencia"))
            {
                const char* modes[] = { "Sólido", "Recorte (folhas, grades)", "Translúcido (vidro, água)" };
                int mode = static_cast<int>(surface.alphaMode);

                if (VertexProperty::Enum("Tipo", mode, modes, 3))
                {
                    surface.alphaMode = static_cast<Vertex::AlphaMode>(mode);

                    if (surface.alphaMode == Vertex::AlphaMode::Blend && surface.opacity >= 1.0f)
                    {
                        surface.opacity = 0.5f;
                    }
                }

                if (surface.alphaMode != Vertex::AlphaMode::Opaque)
                {
                    VertexProperty::Slider("Opacidade", surface.opacity, 0.0f, 1.0f);
                }

                if (surface.alphaMode == Vertex::AlphaMode::Cutout)
                {
                    VertexProperty::Slider("Limite do recorte", surface.alphaCutoff, 0.01f, 1.0f, "%.2f", "Usa o alpha (transparência) da textura");
                }

                VertexProperty::Bool("Dois lados", surface.doubleSided, "Desenha a parte de trás (folhas, planos finos)");
                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        if (VertexInspector::BeginComponent("Repetição da textura", VxIcon::GridView, surface.tilingU != 1.0f || surface.tilingV != 1.0f ? VxComponent_DefaultOpen : 0u))
        {
            if (VertexProperty::Begin("##repeticao"))
            {
                VertexProperty::Float("Horizontal (U)", surface.tilingU, 0.05f, 0.01f, 1000.0f, "%.2f", "2 = a imagem aparece 2 vezes");
                VertexProperty::Float("Vertical (V)", surface.tilingV, 0.05f, 0.01f, 1000.0f, "%.2f");
                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        InstallSceneUndoHooks();

        if (materialCommitPending)
        {
            materialCommitPending = false;
            materialDoc.CommitEdit(material);
        }

        // Ao vivo: os objetos ligados mudam enquanto voce mexe.
        SyncMaterialPreviewToScene(false);
    }
}
