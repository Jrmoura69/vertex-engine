#include "StandardBehaviors.h"

#include "Scene.h"
#include "GameObject.h"
#include "../Audio/AudioSystem.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace Vertex
{
    void RegisterStandardBehaviors(Scene& scene, const BehaviorContext& context)
    {
        /*
            Comportamentos usados pelas cenas de exemplo. O arquivo de cena
            guarda so o NOME; ao carregar, a funcao abaixo e chamada para
            cada objeto que o usa. Os valores vem das propriedades do objeto
            (editaveis no arquivo e no inspetor do F1).
        */

        // ImpactSound: som 3D a cada nova batida.
        // Propriedades: sound, volume, pitch.
        scene.RegisterBehavior("ImpactSound", [context](GameObject& object)
        {
            object.SetOnCollisionEnter([context](GameObject& self, GameObject&)
            {
                if (!context.audio)
                {
                    return;
                }

                context.audio->PlayAt(
                    self.GetString("sound", "Assets/Sounds/bounce.wav"),
                    self.GetWorldPosition(),
                    self.GetFloat("volume", 0.6f),
                    self.GetFloat("pitch", 1.0f));
            });
        });

        // Orbiter: da voltas em torno de um ponto, quicando.
        // Propriedades: center, radius, speed, phase, height, bounce.
        scene.RegisterBehavior("Orbiter", [](GameObject& object)
        {
            object.SetUpdateCallback([time = 0.0f](GameObject& self, float dt) mutable
            {
                time += dt;

                const Vector3 center = self.GetVector3("center", Vector3(0.0f, 0.0f, 0.0f));
                const float radius = self.GetFloat("radius", 3.0f);
                const float angle = time * self.GetFloat("speed", 0.8f) + self.GetFloat("phase", 0.0f);

                self.GetTransform().SetPosition(center + Vector3(
                    std::cos(angle) * radius,
                    self.GetFloat("height", 0.6f) + std::fabs(std::sin(time * 3.0f)) * self.GetFloat("bounce", 1.2f),
                    std::sin(angle) * radius));

                self.GetTransform().Rotate(Vector3(dt * 2.0f, dt * 1.5f, 0.0f));
            });
        });

        // TriggerFeedback: gatilho que pisca numa cor, toca um som e mostra
        // uma mensagem quando algo entra. Propriedades: sound, message, flashColor.
        scene.RegisterBehavior("TriggerFeedback", [context](GameObject& object)
        {
            struct State
            {
                float time = 0.0f;
                Vector3 baseColor;
            };

            auto state = std::make_shared<State>();

            object.SetOnCollisionEnter([context, state](GameObject& self, GameObject& other)
            {
                if (state->time <= 0.0f)
                {
                    state->baseColor = self.GetMaterial().GetBaseColor();
                }

                state->time = 0.8f;

                if (context.audio)
                {
                    context.audio->Play(self.GetString("sound", "Assets/Sounds/coin.wav"), 0.8f);
                }

                if (context.showMessage)
                {
                    context.showMessage(std::string(other.GetName()) + " " + self.GetString("message", "entrou no anel!"));
                }
            });

            // So mexe na cor durante o "pisca": fora dele a cor e livre
            // (o inspetor pode muda-la, e ela vai certa para o arquivo).
            object.SetUpdateCallback([state](GameObject& self, float dt)
            {
                if (state->time <= 0.0f)
                {
                    return;
                }

                state->time = std::max(state->time - dt, 0.0f);

                self.GetMaterial().SetBaseColor(Vector3::Lerp(
                    state->baseColor,
                    self.GetVector3("flashColor", Vector3(0.3f, 1.0f, 0.3f)),
                    state->time / 0.8f));
            });
        });
    }
}
