#pragma once

namespace Vertex
{
    class GameObject;
    class Scene;
    struct Skeleton;
    struct HumanoidMap;

    /*
        MOVIMENTO na cena (docs/Movimento.md).

        Scene::UpdateAnimations chama, para cada objeto com animador:
            Locomotion::Drive(cena, modelo, dt);     // escolhe o estado e a animacao
            animador.Update(dt);
            Locomotion::ApplyIK(cena, modelo, dt);   // pes no chao, olhar, alvos do script

        Quem anda e o corpo (Character/Dynamic) do proprio modelo ou do pai
        mais proximo; o modelo pode ser um filho da capsula.
    */
    namespace Locomotion
    {
        // O objeto cujo deslocamento conta (corpo do modelo ou de um pai).
        GameObject* FindMover(GameObject& animated);

        // Ossos humanos do modelo (guardados no estado de movimento).
        const HumanoidMap& Bones(GameObject& animated);

        void Drive(Scene& scene, GameObject& animated, float deltaTime);
        void ApplyIK(Scene& scene, GameObject& animated, float deltaTime);

        // Precisa de ApplyIK neste frame?
        bool WantsIK(const GameObject& animated);

        // Volta ao comeco (Stop do Play, troca de modelo).
        void Reset(GameObject& animated);
    }
}
