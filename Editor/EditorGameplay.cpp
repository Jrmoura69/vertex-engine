// Vertex Editor - Vida, Agente de navegacao e Navegacao da cena no Inspetor.
//
// A interface usa so os componentes de Framework/VertexUI.h. O desenho
// da navegacao no viewport fica em EditorScene.cpp (junto dos outros
// desenhos da cena).

#include "EditorApp.h"
#include "EditorTheme.h"

#include <algorithm>
#include <cstdio>

namespace VertexEditor
{
    // Botoes para adicionar Vida / Agente (ficam junto de "Adicionar mecânica").
    void EditorApp::DrawGameplayComponents(Vertex::GameObject& object)
    {
        // ---- Vida ----
        if (object.HasHealth())
        {
            VxComponentAction action = VxComponentAction::None;

            if (VertexInspector::BeginComponent("Vida", VxIcon::Heart, VxComponent_DefaultOpen | VxComponent_Removable | VxComponent_Resettable, &action))
            {
                Vertex::HealthSettings& health = object.GetHealth();
                Vertex::HealthState& state = object.GetHealthState();

                if (VertexProperty::Begin("##vida"))
                {
                    if (VertexProperty::Float("Vida máxima", health.maxHealth, 1.0f, 0.01f, 1000000.0f, "%.0f").changed && !IsPlaying())
                    {
                        object.ResetHealth();
                    }

                    VertexProperty::Slider("Invulnerável após golpe (s)", health.invulnerableTime, 0.0f, 5.0f, "%.2f",
                                           "Tempo sem levar dano depois de ser atingido");
                    VertexProperty::Float("Regenera por segundo", health.regeneration, 0.1f, 0.0f, 10000.0f, "%.1f");
                    VertexProperty::Int("Time", health.team, 0.1f, 0, 64, "0 = sem time. Objetos do mesmo time não se ferem.");
                    VertexProperty::Bool("Some ao morrer", health.destroyOnDeath);

                    if (health.destroyOnDeath)
                    {
                        VertexProperty::Slider("Espera para sumir (s)", health.destroyDelay, 0.0f, 10.0f, "%.1f", "Tempo da animação de morte");
                    }

                    VertexProperty::End();
                }

                // Jogando: estado ao vivo e botoes para testar.
                if (IsPlaying())
                {
                    char text[96];
                    std::snprintf(text, sizeof(text), "%s  %.0f / %.0f", state.dead ? "Morto" : "Vida", state.current, health.maxHealth);
                    VertexLayout::TextColored(text, state.dead ? Theme::ErrorColor : Theme::PlayGreen);

                    if (VertexButton("Dano 10", VxButtonStyle::Danger, VxIcon::Damage)) scene.Damage(object, 10.0f);
                    VertexLayout::SameLine();
                    if (VertexButton("Curar 10", VxButtonStyle::Secondary, VxIcon::Heart)) scene.Heal(object, 10.0f);
                    VertexLayout::SameLine();
                    if (VertexButton("Reviver", VxButtonStyle::Ghost, VxIcon::Undo, state.dead)) scene.Revive(object);
                }
                else
                {
                    VertexInspector::Hint("Recebe dano de inimigos, armadilhas e scripts (obj:Damage). Os scripts recebem OnDamage e OnDeath.");
                }

                VertexInspector::EndComponent();
            }

            if (action == VxComponentAction::Remove)
            {
                RecordUndo("Remover Vida");
                object.RemoveHealth();
                MarkDirty();
            }
            else if (action == VxComponentAction::Reset)
            {
                RecordUndo("Restaurar Vida");
                object.AddHealth(Vertex::HealthSettings());
                MarkDirty();
            }
        }

        // ---- Agente de navegacao ----
        if (object.HasNavAgent())
        {
            VxComponentAction action = VxComponentAction::None;

            if (VertexInspector::BeginComponent("Agente de navegação", VxIcon::Route,
                                                VxComponent_DefaultOpen | VxComponent_Removable | VxComponent_Resettable, &action))
            {
                Vertex::NavAgentSettings& agent = object.GetNavAgent();

                if (VertexProperty::Begin("##agente"))
                {
                    VertexProperty::Slider("Velocidade (m/s)", agent.speed, 0.0f, 20.0f, "%.1f");
                    VertexProperty::Slider("Giro (graus/s)", agent.turnSpeed, 30.0f, 1440.0f, "%.0f");
                    VertexProperty::Slider("Para a (metros)", agent.stoppingDistance, 0.05f, 5.0f, "%.2f", "Distância do destino em que para");
                    VertexProperty::Bool("Vira para onde anda", agent.rotate);
                    VertexProperty::End();
                }

                const Vertex::NavAgentState& state = object.GetNavAgentState();

                if (IsPlaying())
                {
                    char text[96];
                    std::snprintf(text, sizeof(text), state.moving ? "Andando: %zu pontos no caminho" : "Parado", state.path.size() - std::min(state.next, state.path.size()));
                    VertexLayout::Text(text, true);
                }
                else
                {
                    const bool character = object.GetBody().type == Vertex::BodyType::Character;
                    VertexInspector::Hint(character ? "Anda pelo controlador de personagem (gravidade, degraus). Scripts: obj:MoveTo(destino)."
                                                    : "Sem corpo Character: desliza pela navegação, colado no chão. Scripts: obj:MoveTo(destino).");
                }

                VertexInspector::EndComponent();
            }

            if (action == VxComponentAction::Remove)
            {
                RecordUndo("Remover agente");
                object.RemoveNavAgent();
                MarkDirty();
            }
            else if (action == VxComponentAction::Reset)
            {
                RecordUndo("Restaurar agente");
                object.AddNavAgent(Vertex::NavAgentSettings());
                MarkDirty();
            }
        }

        // ---- Adicionar ----
        if (!object.HasHealth() || !object.HasNavAgent())
        {
            VertexLayout::Spacing(4.0f);

            if (!object.HasHealth())
            {
                if (VertexButton("Vida", VxButtonStyle::Secondary, VxIcon::Heart, !IsPlaying()))
                {
                    RecordUndo("Adicionar Vida");
                    object.AddHealth(Vertex::HealthSettings());
                    MarkDirty();
                }

                VertexLayout::Tooltip("Pode levar dano, ser curado e morrer");
                if (!object.HasNavAgent()) VertexLayout::SameLine();
            }

            if (!object.HasNavAgent())
            {
                if (VertexButton("Agente de navegação", VxButtonStyle::Secondary, VxIcon::Route, !IsPlaying()))
                {
                    RecordUndo("Adicionar agente");
                    object.AddNavAgent(Vertex::NavAgentSettings());
                    MarkDirty();
                }

                VertexLayout::Tooltip("Anda sozinho até um destino desviando de obstáculos");
            }
        }
    }

    // Configuracoes da navegacao (no Inspetor sem nada selecionado).
    void EditorApp::DrawNavigationSettings()
    {
        if (!VertexInspector::BeginComponent("Navegação", VxIcon::Route, 0u))
        {
            return;
        }

        Vertex::NavigationSettings& settings = scene.GetNavigationSettings();
        const Vertex::NavigationSettings before = settings;

        if (VertexProperty::Begin("##navegacao"))
        {
            VertexProperty::Bool("Gerar no Play", settings.enabled, "Gera sozinha quando um agente pede caminho");
            VertexProperty::Slider("Tamanho da célula", settings.cellSize, 0.1f, 2.0f, "%.2f m", "Menor = mais preciso (e mais lento para gerar)");
            VertexProperty::Slider("Raio do agente", settings.agentRadius, 0.0f, 3.0f, "%.2f m", "Distância mínima das paredes");
            VertexProperty::Slider("Altura do agente", settings.agentHeight, 0.3f, 6.0f, "%.2f m", "Espaço livre necessário acima do chão");
            VertexProperty::Slider("Degrau máximo", settings.maxStep, 0.0f, 2.0f, "%.2f m");
            VertexProperty::Slider("Rampa máxima", settings.maxSlope, 0.0f, 89.0f, "%.0f°");
            VertexProperty::Bool("Área automática", settings.autoBounds, "Cobre tudo que tem colisor parado");

            if (!settings.autoBounds)
            {
                VertexProperty::Vec3("Área: mínimo", &settings.boundsMin.x, 0.5f, "%.1f");
                VertexProperty::Vec3("Área: máximo", &settings.boundsMax.x, 0.5f, "%.1f");
            }

            VertexProperty::Bool("Mostrar no viewport", showNavigation);
            VertexProperty::End();
        }

        const bool changed = before.cellSize != settings.cellSize || before.agentRadius != settings.agentRadius ||
                             before.agentHeight != settings.agentHeight || before.maxStep != settings.maxStep ||
                             before.maxSlope != settings.maxSlope || before.autoBounds != settings.autoBounds ||
                             !(before.boundsMin == settings.boundsMin) || !(before.boundsMax == settings.boundsMax);

        if (changed && !IsPlaying())
        {
            scene.GetNavigation().Clear();   // a desenhada nao vale mais
        }

        if (VertexButton("Gerar agora", VxButtonStyle::Primary, VxIcon::Route))
        {
            if (scene.BuildNavigation())
            {
                const Vertex::NavigationGrid& nav = scene.GetNavigation();
                char text[160];
                std::snprintf(text, sizeof(text), "Navegação gerada: %d células andáveis (%dx%d, %.2f m) em %.0f ms", nav.GetWalkableCount(), nav.GetWidth(),
                              nav.GetDepth(), nav.GetCellSize(), nav.GetBuildMilliseconds());
                Notify(text, VxNotifyKind::Success);
                showNavigation = true;
            }
            else
            {
                Notify("Nada andável: a cena precisa de chão com colisor parado", VxNotifyKind::Warning);
            }
        }

        const Vertex::NavigationGrid& nav = scene.GetNavigation();

        if (nav.IsBuilt())
        {
            char text[160];
            std::snprintf(text, sizeof(text), "%d células andáveis · grade %dx%d de %.2f m · %.0f ms", nav.GetWalkableCount(), nav.GetWidth(), nav.GetDepth(),
                          nav.GetCellSize(), nav.GetBuildMilliseconds());
            VertexLayout::Text(text, true);
        }
        else
        {
            VertexInspector::Hint("A navegação é gerada a partir dos colisores parados. Gere para ver por onde os agentes podem andar.");
        }

        VertexInspector::EndComponent();
    }
}
