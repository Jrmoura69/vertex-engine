// Vertex Editor - Smart Setup: cartao "Vertex detectou..." quando um
// modelo entra na cena, janela de opcoes de cada perfil e botao no
// Inspetor. A analise e a montagem ficam em SmartSetup.cpp (sem ImGui);
// aqui so a interface, com os componentes de Framework/VertexUI.h.

#include "EditorApp.h"
#include "EditorTheme.h"

#include <algorithm>
#include <cstdio>
#include <iostream>

namespace VertexEditor
{
    namespace
    {
        // Lista para escolher a animacao de um papel: "(nenhuma)" + clipes.
        bool RoleCombo(const char* label, std::string& value, const std::vector<std::string>& clips)
        {
            std::vector<std::string> names{ "(nenhuma)" };
            names.insert(names.end(), clips.begin(), clips.end());
            std::vector<const char*> pointers;
            for (const std::string& name : names) pointers.push_back(name.c_str());

            const auto at = std::find(names.begin() + 1, names.end(), value);
            int index = value.empty() || at == names.end() ? 0 : static_cast<int>(at - names.begin());

            if (VertexProperty::Enum(label, index, pointers.data(), static_cast<int>(pointers.size())).changed)
            {
                value = index == 0 ? std::string() : names[static_cast<size_t>(index)];
                return true;
            }

            return false;
        }

        void NameField(const char* label, std::string& value)
        {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
            if (VertexProperty::Text(label, buffer, sizeof(buffer)).changed) value = buffer;
        }
    }

    // Analisa e mostra o cartao (fromDrop: o modelo acabou de entrar na cena).
    void EditorApp::OfferSmartSetup(Vertex::GameObject& object, bool fromDrop)
    {
        SmartAnalysis analysis = AnalyzeObject(scene, object);

        if (!analysis.valid || analysis.suggestions.empty())
        {
            if (!fromDrop)
            {
                Notify(analysis.alreadyPlayable ? object.GetName() + std::string(" já está configurado")
                                                : std::string("Smart Setup: nada para sugerir para ") + object.GetName(),
                       VxNotifyKind::Info);
            }

            return;
        }

        smartObject = object.GetId();
        smartAnalysis = std::move(analysis);
        smartCardOpen = true;
        smartDialog = -1;
    }

    Vertex::GameObject* EditorApp::SmartTarget()
    {
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);
            if (object && object->GetId() == smartObject) return object;
        }

        return nullptr;
    }

    bool EditorApp::ApplySmartProfile(SmartProfile profile)
    {
        Vertex::GameObject* model = SmartTarget();

        if (!model || IsPlaying())
        {
            return false;
        }

        // A analise pode ter envelhecido (o modelo foi movido): refaz.
        const SmartAnalysis fresh = AnalyzeObject(scene, *model);
        std::vector<std::string> report;
        Vertex::GameObject* root = nullptr;
        const char* labels[] = { "Personagem Jogável", "Inimigo", "Veículo", "Porta", "Coletável" };
        const char* label = labels[std::clamp(static_cast<int>(profile), 0, 4)];

        RecordUndo(std::string("Smart Setup: ") + label);

        switch (profile)
        {
        case SmartProfile::PlayableCharacter: root = ApplyPlayableCharacter(scene, *model, fresh, smartPlayable, &report); break;
        case SmartProfile::Enemy: root = ApplyEnemy(scene, *model, fresh, smartEnemy, &report); break;
        case SmartProfile::Vehicle: root = ApplyVehicle(scene, *model, fresh, smartVehicle, &report); break;
        case SmartProfile::Door: root = ApplyDoor(scene, *model, fresh, smartDoor, &report); break;
        case SmartProfile::Collectible: root = ApplyCollectible(scene, *model, fresh, smartCollectible, &report); break;
        }

        if (!root)
        {
            Notify("Smart Setup: não foi possível montar o perfil", VxNotifyKind::Error);
            return false;
        }

        MarkDirty();
        Select(root);
        panels.Focus("Inspector");
        smartCardOpen = false;
        smartDialog = -1;

        std::cout << "Smart Setup (" << label << ") em \"" << root->GetName() << "\":\n";
        for (const std::string& line : report) std::cout << "  - " << line << "\n";

        Notify(std::string("Smart Setup pronto: ") + label + " \"" + root->GetName() + "\" (" + std::to_string(report.size()) + " passos; aperte Play)",
               VxNotifyKind::Success);
        return true;
    }

    // ---- Cartao no canto de baixo do viewport ----
    void EditorApp::DrawSmartSetupCard()
    {
        if (!smartCardOpen)
        {
            return;
        }

        Vertex::GameObject* model = SmartTarget();

        if (!model || IsPlaying() || viewWidth < 200.0f)
        {
            if (!model) smartCardOpen = false;
            return;
        }

        const float width = std::min(470.0f, viewWidth - 32.0f);

        if (VertexCard::Begin("##smartSetupCard", viewX + viewWidth * 0.5f, viewY + viewHeight - 16.0f, width))
        {
            VertexLayout::Title("Vertex Smart Setup", VxIcon::Mechanic);
            VertexLayout::SameLine();
            VertexLayout::SetCursorX(width - 40.0f);

            if (VertexIconButton("##fecharSmart", VxIcon::Error, "Agora não"))
            {
                smartCardOpen = false;
            }

            std::string detected = "Detectei \"" + smartAnalysis.name + "\"";
            if (smartAnalysis.hasSkeleton) detected += ": personagem com " + std::to_string(smartAnalysis.clips.size()) + " animações";
            else if (!smartAnalysis.suggestions.empty() && smartAnalysis.suggestions.front().profile == SmartProfile::Vehicle) detected += ": veículo com 4 rodas";
            else if (!smartAnalysis.suggestions.empty() && smartAnalysis.suggestions.front().profile == SmartProfile::Door) detected += ": parece uma porta";
            else if (!smartAnalysis.suggestions.empty() && smartAnalysis.suggestions.front().profile == SmartProfile::Collectible) detected += ": parece um item";
            VertexLayout::TextWrapped(detected.c_str());

            if (!smartAnalysis.suggestions.empty())
            {
                for (const std::string& reason : smartAnalysis.suggestions.front().reasons)
                {
                    VertexLayout::TextWrapped(("• " + reason).c_str(), true);
                }
            }

            VertexLayout::Spacing(6.0f);
            bool first = true;

            for (const SmartSuggestion& suggestion : smartAnalysis.suggestions)
            {
                if (!first) VertexLayout::SameLine();
                const VxIcon icons[] = { VxIcon::Player, VxIcon::Enemy, VxIcon::Car, VxIcon::Door, VxIcon::Coin };
                const VxIcon icon = icons[std::clamp(static_cast<int>(suggestion.profile), 0, 4)];

                if (VertexButton((suggestion.label + "##smart" + std::to_string(static_cast<int>(suggestion.profile))).c_str(),
                                 first ? VxButtonStyle::Primary : VxButtonStyle::Secondary, icon))
                {
                    smartDialog = static_cast<int>(suggestion.profile);

                    switch (suggestion.profile)
                    {
                    case SmartProfile::PlayableCharacter: smartPlayable = DefaultPlayableOptions(smartAnalysis); break;
                    case SmartProfile::Enemy: smartEnemy = DefaultEnemyOptions(smartAnalysis); break;
                    case SmartProfile::Vehicle: smartVehicle = DefaultVehicleOptions(smartAnalysis); break;
                    case SmartProfile::Door: smartDoor = DefaultDoorOptions(smartAnalysis); break;
                    case SmartProfile::Collectible: smartCollectible = DefaultCollectibleOptions(smartAnalysis); break;
                    }

                    VertexModal::Open("##smartOpcoes");
                }

                first = false;
            }

            VertexLayout::SameLine();
            if (VertexButton("Agora não", VxButtonStyle::Ghost)) smartCardOpen = false;
        }

        VertexCard::End();
    }

    // ---- Janela de opcoes do perfil ----
    void EditorApp::DrawSmartSetupDialogs()
    {
        if (smartDialog < 0)
        {
            return;
        }

        if (smartDialog >= static_cast<int>(SmartProfile::Vehicle))
        {
            DrawSmartSetupObjectDialog();
            return;
        }

        const bool player = smartDialog == static_cast<int>(SmartProfile::PlayableCharacter);
        const char* title = player ? "Criar Personagem Jogável" : "Criar Inimigo";

        if (!VertexModal::Begin("##smartOpcoes", title, 600.0f))
        {
            return;
        }

        VertexLayout::TextWrapped(player ? "A Vertex vai criar a cápsula (corpo Character), pôr o modelo dentro, ligar o controle, a câmera e as animações."
                                         : "A Vertex vai criar a cápsula (corpo Character), pôr o modelo dentro, ligar Vida, navegação e a mecânica Inimigo.",
                                  true);
        VertexLayout::Spacing(4.0f);

        float& radius = player ? smartPlayable.capsuleRadius : smartEnemy.capsuleRadius;
        float& height = player ? smartPlayable.capsuleHeight : smartEnemy.capsuleHeight;
        bool& facesPlusZ = player ? smartPlayable.modelFacesPlusZ : smartEnemy.modelFacesPlusZ;
        std::string* roles = player ? smartPlayable.roles : smartEnemy.roles;

        if (VertexInspector::BeginComponent("Geral", player ? VxIcon::Player : VxIcon::Enemy))
        {
            if (VertexProperty::Begin("##smartGeral"))
            {
                NameField("Nome", player ? smartPlayable.name : smartEnemy.name);

                if (player)
                {
                    VertexProperty::Slider("Velocidade (m/s)", smartPlayable.speed, 0.5f, 20.0f, "%.1f");
                    VertexProperty::Slider("Correndo (m/s)", smartPlayable.runSpeed, 0.5f, 30.0f, "%.1f");
                    VertexProperty::Slider("Pulo (m)", smartPlayable.jumpHeight, 0.0f, 10.0f, "%.2f");
                    VertexProperty::Bool("Ataca com clique", smartPlayable.canAttack);
                }
                else
                {
                    VertexProperty::Slider("Patrulhando (m/s)", smartEnemy.patrolSpeed, 0.0f, 20.0f, "%.1f");
                    VertexProperty::Slider("Perseguindo (m/s)", smartEnemy.chaseSpeed, 0.0f, 30.0f, "%.1f");
                    VertexProperty::Slider("Visão (m)", smartEnemy.sight, 1.0f, 100.0f, "%.0f");
                    VertexProperty::Slider("Dano", smartEnemy.damage, 0.0f, 200.0f, "%.0f");
                    VertexProperty::Slider("Vida", smartEnemy.maxHealth, 1.0f, 1000.0f, "%.0f");
                    VertexProperty::Int("Time", smartEnemy.team, 0.1f, 0, 64, "Mesmo time não se fere (o jogador fica no time 1)");
                }

                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        if (VertexInspector::BeginComponent("Cápsula", VxIcon::Collider, 0u))
        {
            if (VertexProperty::Begin("##smartCapsula"))
            {
                VertexProperty::Slider("Altura (m)", height, 0.2f, 10.0f, "%.2f", "Do pé ao topo da cabeça (medido no modelo)");
                VertexProperty::Slider("Raio (m)", radius, 0.05f, 3.0f, "%.2f");
                const char* fronts[] = { "+Z (padrão glTF / Mixamo)", "-Z" };
                int front = facesPlusZ ? 0 : 1;
                if (VertexProperty::Enum("Frente do modelo", front, fronts, 2).changed) facesPlusZ = front == 0;
                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        if (player && VertexInspector::BeginComponent("Componentes", VxIcon::Mechanic))
        {
            if (VertexProperty::Begin("##smartComponentes"))
            {
                VertexProperty::Bool("Vida", smartPlayable.addHealth);
                if (smartPlayable.addHealth)
                {
                    VertexProperty::Slider("Vida máxima", smartPlayable.maxHealth, 1.0f, 1000.0f, "%.0f");
                    VertexProperty::Bool("Barra de vida", smartPlayable.addHealthBar, "No canto da tela");
                }
                VertexProperty::Bool("Inventário", smartPlayable.addInventory, "Pega itens e abre portas com chave");
                VertexProperty::Bool("Câmera 3ª pessoa", smartPlayable.addCamera, "Usa a que já existir na cena, se houver");
                if (smartPlayable.addCamera) VertexProperty::Slider("Distância", smartPlayable.cameraDistance, 1.0f, 40.0f, "%.1f m");
                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        if (!player && VertexInspector::BeginComponent("Componentes", VxIcon::Mechanic, 0u))
        {
            if (VertexProperty::Begin("##smartComponentesInimigo"))
            {
                VertexProperty::Bool("Barra de vida", smartEnemy.addHealthBar, "Em cima do inimigo");
                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        const std::string animationsTitle = "Animações (" + std::to_string(smartAnalysis.clips.size()) + " no modelo)";

        if (VertexInspector::BeginComponent(animationsTitle.c_str(), VxIcon::Play, smartAnalysis.clips.empty() ? 0u : VxComponent_DefaultOpen))
        {
            if (smartAnalysis.clips.empty())
            {
                VertexInspector::Hint("Este modelo não tem animações. Ele vai se mover sem animar (dá para trocar o modelo depois).");
            }
            else if (VertexProperty::Begin("##smartAnimacoes"))
            {
                for (int r = 0; r < static_cast<int>(SmartRole::Count); ++r)
                {
                    if (!player && static_cast<SmartRole>(r) == SmartRole::Jump) continue;
                    RoleCombo(SmartRoleName(static_cast<SmartRole>(r)), roles[r], smartAnalysis.clips);
                }

                VertexProperty::End();
            }

            VertexInspector::EndComponent();
        }

        VertexLayout::Spacing(8.0f);

        if (VertexButton(player ? "Criar Personagem Jogável" : "Criar Inimigo", VxButtonStyle::Primary, player ? VxIcon::Player : VxIcon::Enemy))
        {
            VertexModal::Close();
            ApplySmartProfile(player ? SmartProfile::PlayableCharacter : SmartProfile::Enemy);
        }

        VertexLayout::SameLine();

        if (VertexButton("Cancelar", VxButtonStyle::Secondary))
        {
            VertexModal::Close();
            smartDialog = -1;
        }

        VertexModal::End();
    }

    // ---- Janela de opcoes: veiculo, porta, coletavel ----
    bool EditorApp::DrawSmartSetupObjectDialog()
    {
        const SmartProfile profile = static_cast<SmartProfile>(smartDialog);
        const char* titles[] = { "", "", "Criar Veículo", "Criar Porta", "Criar Coletável" };
        const char* title = titles[std::clamp(smartDialog, 0, 4)];

        if (!VertexModal::Begin("##smartOpcoes", title, 560.0f))
        {
            return false;
        }

        if (profile == SmartProfile::Vehicle)
        {
            VertexLayout::TextWrapped("A Vertex vai criar a caixa de colisão do corpo, o corpo dinâmico, pôr cada roda num pivô que a física gira e "
                                      "esterça, e ligar o Controle de Veículo.", true);
            std::string wheels = "Rodas: ";
            for (size_t i = 0; i < smartAnalysis.wheelNames.size(); ++i) wheels += (i ? ", " : "") + smartAnalysis.wheelNames[i];
            VertexLayout::Text(wheels.c_str(), true);

            if (VertexProperty::Begin("##smartVeiculo"))
            {
                NameField("Nome", smartVehicle.name);
                const char* fronts[] = { "+Z", "-Z", "+X", "-X" };
                VertexProperty::Enum("Frente do modelo", smartVehicle.frontAxis, fronts, 4, "Para onde o carro aponta no modelo (a Vertex chuta pelo lado comprido)");
                VertexProperty::Slider("Massa (kg)", smartVehicle.mass, 50.0f, 20000.0f, "%.0f");
                VertexProperty::Slider("Motor (Nm)", smartVehicle.enginePower, 50.0f, 10000.0f, "%.0f");
                VertexProperty::Slider("Virada máxima", smartVehicle.maxSteer, 5.0f, 60.0f, "%.0f°");
                VertexProperty::Slider("Suspensão (m)", smartVehicle.suspension, 0.05f, 1.5f, "%.2f");
                VertexProperty::Bool("Tração 4x4", smartVehicle.fourWheelDrive);
                VertexProperty::Bool("Velocímetro", smartVehicle.showSpeedometer);
                VertexProperty::Bool("Câmera segue", smartVehicle.addCamera, "Usa a câmera em terceira pessoa que já existir");
                if (smartVehicle.addCamera) VertexProperty::Slider("Distância", smartVehicle.cameraDistance, 2.0f, 60.0f, "%.1f m");
                VertexProperty::End();
            }
        }
        else if (profile == SmartProfile::Door)
        {
            VertexLayout::TextWrapped("A Vertex vai pôr a porta num pivô na dobradiça (ela gira na ponta), com colisor que acompanha, "
                                      "e ligar Interagível + Porta.", true);

            if (VertexProperty::Begin("##smartPorta"))
            {
                NameField("Nome", smartDoor.name);
                const char* axis = smartAnalysis.doorLongAxis == 0 ? "X" : "Z";
                const std::string sideA = std::string("Ponta -") + axis;
                const std::string sideB = std::string("Ponta +") + axis;
                const char* sides[] = { sideA.c_str(), sideB.c_str() };
                VertexProperty::Enum("Dobradiça", smartDoor.hingeSide, sides, 2, "Em qual ponta a porta gira");
                VertexProperty::Slider("Ângulo", smartDoor.angle, 10.0f, 180.0f, "%.0f°");
                VertexProperty::Slider("Tempo (s)", smartDoor.time, 0.05f, 5.0f, "%.2f");
                VertexProperty::Bool("Abre com a tecla E", smartDoor.interact);
                VertexProperty::Bool("Começa trancada", smartDoor.locked);
                NameField("Exige item", smartDoor.key);
                if (!smartDoor.key.empty()) VertexProperty::Bool("Gasta o item", smartDoor.consumeKey);
                VertexProperty::Slider("Fecha sozinha (s)", smartDoor.autoClose, 0.0f, 60.0f, "%.0f", "0 = fica aberta");
                VertexProperty::End();
            }
        }
        else
        {
            VertexLayout::TextWrapped("O objeto vira um item: gira, flutua e vai para o Inventário de quem encosta.", true);

            if (VertexProperty::Begin("##smartColetavel"))
            {
                NameField("Item", smartCollectible.item);
                const char* categories[] = { "Item", "Moeda", "Chave", "Equipamento", "Consumível" };
                int category = 0;
                for (int i = 0; i < 5; ++i) if (smartCollectible.category == categories[i]) category = i;
                if (VertexProperty::Enum("Categoria", category, categories, 5).changed) smartCollectible.category = categories[category];
                VertexProperty::Int("Quantidade", smartCollectible.amount, 0.2f, 1, 9999);
                VertexProperty::Slider("Raio para pegar", smartCollectible.radius, 0.1f, 10.0f, "%.2f m");
                VertexProperty::Slider("Girar (graus/s)", smartCollectible.spin, -720.0f, 720.0f, "%.0f");
                VertexProperty::Slider("Flutuar (m)", smartCollectible.bob, 0.0f, 2.0f, "%.2f");
                VertexProperty::End();
            }
        }

        VertexLayout::Spacing(8.0f);

        if (VertexButton(title, VxButtonStyle::Primary, VxIcon::Mechanic))
        {
            VertexModal::Close();
            ApplySmartProfile(profile);
        }

        VertexLayout::SameLine();

        if (VertexButton("Cancelar", VxButtonStyle::Secondary))
        {
            VertexModal::Close();
            smartDialog = -1;
        }

        VertexModal::End();
        return true;
    }

    // ---- Botao no Inspetor ----
    void EditorApp::DrawSmartSetupInspector(Vertex::GameObject& object)
    {
        if (IsPlaying())
        {
            return;
        }

        // Precisa ter malha (nele ou nos filhos: modelos importados).
        bool hasMesh = object.HasMesh();

        for (size_t i = 0; i < scene.GetGameObjectCount() && !hasMesh; ++i)
        {
            const Vertex::GameObject* part = scene.GetGameObject(i);
            if (part && part->GetParent() == &object && part->HasMesh()) hasMesh = true;
        }

        if (!hasMesh)
        {
            return;
        }

        // Ja dentro de um personagem montado: nada a oferecer.
        if (object.GetParent() && object.GetParent()->GetBody().type == Vertex::BodyType::Character)
        {
            return;
        }

        if (VertexButton("Smart Setup…", VxButtonStyle::Ghost, VxIcon::Mechanic))
        {
            OfferSmartSetup(object, false);
        }

        VertexLayout::Tooltip("A Vertex analisa o modelo e oferece perfis prontos (Personagem Jogável, Inimigo, Veículo, Porta, Coletável)");
    }
}
