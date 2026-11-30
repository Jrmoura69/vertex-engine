// Secao "Movimento" do Inspetor (objetos com animador): estados automaticos
// (parado, andando, correndo, pulando, caindo, aterrissando), pes no chao
// com IK e a cabeca olhando para um alvo. A logica fica na engine
// (Animation/Humanoid, Scenes/Locomotion); aqui so os campos.

#include "EditorApp.h"
#include "EditorTheme.h"
#include "Scenes/Locomotion.h"

#include <cstdio>
#include <string>
#include <vector>

namespace VertexEditor
{
    namespace
    {
        bool ChooseText(const char* label, std::string& value, const std::vector<std::string>& options, const std::vector<std::string>& shown, const char* tooltip)
        {
            std::vector<const char*> names;
            int index = 0;
            for (size_t i = 0; i < options.size(); ++i)
            {
                names.push_back(shown[i].c_str());
                if (options[i] == value) index = static_cast<int>(i);
            }
            if (!VertexProperty::Enum(label, index, names.data(), static_cast<int>(names.size()), tooltip).changed) return false;
            value = options[static_cast<size_t>(index)];
            return true;
        }
    }

    void EditorApp::DrawMovementInspector(Vertex::GameObject& object)
    {
        if (!object.HasAnimator() || !object.GetAnimator().GetData())
        {
            return;
        }

        const Vertex::AnimationSet& data = *object.GetAnimator().GetData();
        Vertex::LocomotionSettings& m = object.GetLocomotion();

        if (!VertexInspector::BeginComponent("Movimento##movimento", VxIcon::Player, m.enabled || m.lookAt ? VxComponent_DefaultOpen : 0u))
        {
            return;
        }

        VertexInspector::Hint("Troca sozinho entre parado, andando, correndo, pulando, caindo e aterrissando pela velocidade do corpo; os pés pisam certo em degraus e rampas.");

        const Vertex::HumanoidMap& bones = Vertex::Locomotion::Bones(object);

        if (VertexProperty::Begin("##movimentoLigar", 150.0f))
        {
            if (VertexProperty::Bool("Animar sozinho", m.enabled, "Escolhe a animação pelo movimento do corpo (Character/Dynamic) deste objeto ou do pai").changed && m.enabled && !m.HasAnyClip())
            {
                m.AutoClips(data);
            }

            VertexProperty::End();
        }

        // ---- Animacoes de cada estado ----
        if (m.enabled)
        {
            std::vector<std::string> options{ "" };
            std::vector<std::string> shown{ "(nenhuma)" };
            for (const Vertex::AnimationClip& clip : data.clips)
            {
                options.push_back(clip.name);
                char label[192];
                std::snprintf(label, sizeof(label), "%s  (%.2f s)", clip.name.c_str(), clip.duration);
                shown.push_back(label);
            }

            static const char* const tips[] = {
                "Sem andar (velocidade quase zero)",
                "Até a velocidade de correr; mistura com a de correr no meio",
                "Velocidade alta",
                "Saiu do chão subindo (toca uma vez)",
                "No ar descendo ou caiu de um lugar alto",
                "Tocou o chão depois de uma queda grande (toca uma vez)",
            };

            if (VertexProperty::Begin("##movimentoClips", 150.0f))
            {
                for (int i = 0; i < static_cast<int>(Vertex::MoveState::Count); ++i)
                {
                    ChooseText(Vertex::MoveStateLabel(static_cast<Vertex::MoveState>(i)), m.clips[i], options, shown, tips[i]);
                }

                VertexProperty::Float("Andando a (m/s)", m.walkSpeed, 0.05f, 0.1f, 20.0f, "%.2f", "Velocidade em que a animação de andar toca normal");
                VertexProperty::Float("Correndo a (m/s)", m.runSpeed, 0.05f, 0.2f, 40.0f, "%.2f", "Velocidade em que a animação de correr toca normal");
                VertexProperty::Bool("Pés sem patinar", m.matchSpeed, "Acelera ou desacelera a animação conforme a velocidade do corpo");
                VertexProperty::End();
            }

            if (VertexButton("Achar animações pelos nomes", VxButtonStyle::Ghost, VxIcon::Search))
            {
                RecordUndo("Achar animações");
                for (std::string& clip : m.clips) clip.clear();
                const int found = m.AutoClips(data);
                VertexNotification::Push(std::to_string(found) + " de 6 animações achadas", found ? VxNotifyKind::Success : VxNotifyKind::Warning);
            }
            VertexLayout::Tooltip("Idle/Walk/Run/Jump/Fall/Land, em português ou do Mixamo");

            // ---- Pes no chao ----
            VertexLayout::Spacing(4.0f);
            VertexLayout::Text("Pés no chão (IK)", true);

            if (VertexProperty::Begin("##movimentoPes", 150.0f))
            {
                VertexProperty::Bool("Pés no degrau", m.feetIK, bones.HasLegs() ? "Cada pé acha o chão embaixo dele; o quadril desce se precisar"
                                                                                   : "Precisa de coxa, canela e pé nos dois lados");
                if (m.feetIK)
                {
                    VertexProperty::Float("Alcance (m)", m.maxStep, 0.01f, 0.0f, 2.0f, "%.2f", "Maior diferença de altura que um pé alcança");
                    VertexProperty::Bool("Acompanhar a rampa", m.alignFeet, "O pé inclina junto com o chão");
                }
                VertexProperty::End();
            }
        }

        // ---- Olhar ----
        VertexLayout::Spacing(4.0f);
        VertexLayout::Text("Olhar", true);

        if (VertexProperty::Begin("##movimentoOlhar", 150.0f))
        {
            VertexProperty::Bool("Olhar para um alvo", m.lookAt, bones.HasHead() ? "A cabeça, o pescoço e o peito viram para o alvo" : "O modelo não tem um osso de cabeça");

            if (m.lookAt)
            {
                std::vector<std::string> names{ "" };
                for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                {
                    const Vertex::GameObject* other = scene.GetGameObject(i);
                    if (other && other != &object) names.push_back(other->GetName());
                }
                std::vector<std::string> shownNames = names;
                shownNames[0] = "(nenhum)";
                ChooseText("Alvo", m.lookTarget, names, shownNames, "Se for um boneco, olha para a cabeça dele");
                VertexProperty::Slider("Até (graus)", m.lookAngle, 10.0f, 120.0f, "%.0f°", "Quanto pode virar; atrás disso desiste e olha para a frente");
            }

            // ---- Situacao ----
            char found[160];
            if (bones.HasLegs() && bones.HasArms() && bones.HasHead()) std::snprintf(found, sizeof(found), "%d achados: pernas, braços e cabeça", bones.Found());
            else std::snprintf(found, sizeof(found), "%d achados%s%s%s", bones.Found(), bones.HasLegs() ? "" : " · sem pernas p/ IK",
                               bones.HasArms() ? "" : " · sem braços", bones.HasHead() ? "" : " · sem cabeça");
            VertexProperty::ReadOnly("Ossos", found);

            if (IsPlaying() && m.enabled)
            {
                const Vertex::LocomotionRuntime& r = object.GetMovement();
                char now[128];
                std::snprintf(now, sizeof(now), "%s · %.1f m/s%s", Vertex::MoveStateLabel(r.state), r.speed, r.suspended ? " · script por cima" : "");
                VertexProperty::ReadOnly("Agora", now);
            }

            VertexProperty::End();
        }

        VertexInspector::Hint("Script: obj.movementState, obj:HeadLookAt(alvo), obj:SetIKTarget(\"maoDireita\", alvo), obj:PlayAnimationOnce(\"Attack\")");
        VertexInspector::EndComponent();
    }
}
