#pragma once

#include <functional>
#include <string>

namespace Vertex
{
    class Scene;
    class AudioSystem;

    // O que os comportamentos prontos podem usar do programa que os roda
    // (o jogo ou o editor no modo Play). Tudo opcional.
    struct BehaviorContext
    {
        AudioSystem* audio = nullptr;                          // precisa durar mais que a cena
        std::function<void(const std::string&)> showMessage;   // texto na tela / no console
    };

    /*
        Comportamentos prontos, registrados pelo NOME na cena (o arquivo
        .vscene guarda so o nome). O jogo e o editor registram os mesmos,
        entao o Play do editor faz exatamente o que o jogo faz.

          ImpactSound      som 3D a cada batida (sound, volume, pitch)
          Orbiter          da voltas quicando (center, radius, speed, phase, height, bounce)
          TriggerFeedback  gatilho que pisca, toca som e mostra mensagem
                           (sound, message, flashColor)
    */
    void RegisterStandardBehaviors(Scene& scene, const BehaviorContext& context);
}
