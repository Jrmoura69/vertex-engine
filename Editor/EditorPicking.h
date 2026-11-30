#pragma once

#include "Math/Vector3.h"

#include <vector>

namespace Vertex
{
    class GameObject;
    class Scene;
}

namespace VertexEditor
{
    /*
        Clicar em objetos na cena do editor.

        O editor nao usa a fisica para isso (objetos sem colisor tambem
        precisam ser clicaveis): o raio do mouse e testado contra os
        triangulos de cada malha.
    */
    namespace EditorPicking
    {
        struct Hit
        {
            Vertex::GameObject* object = nullptr;
            Vertex::Vector3 point;
            float distance = 0.0f;
        };

        // Primeiro objeto ativo com malha atingido pelo raio.
        // 'direction' deve estar normalizada.
        // Objetos travados (ele ou um pai, GameObject::IsLocked) sao ignorados.
        bool Pick(Vertex::Scene& scene, const Vertex::Vector3& origin, const Vertex::Vector3& direction, Hit& outHit);
        bool LockedInHierarchy(const Vertex::GameObject& object);

        // Raio contra o chao horizontal y = height (so a frente da camera).
        bool RayPlaneY(const Vertex::Vector3& origin, const Vertex::Vector3& direction, float height, Vertex::Vector3& outPoint);

        // Caixa (no mundo) que envolve o objeto e os filhos.
        // false se nenhum deles tiver malha.
        bool WorldBounds(const Vertex::Scene& scene, const Vertex::GameObject& object, Vertex::Vector3& outMin, Vertex::Vector3& outMax);

        // 'object' e 'ancestor' ou esta abaixo dele na hierarquia?
        bool IsDescendantOf(const Vertex::GameObject& object, const Vertex::GameObject& ancestor);

        // O objeto e todos os descendentes (para o contorno).
        std::vector<const Vertex::GameObject*> CollectWithChildren(const Vertex::Scene& scene, const Vertex::GameObject& root);

        /*
            Qual objeto selecionar ao clicar em 'hit', como na Unity: o
            primeiro clique escolhe o objeto do topo (o modelo inteiro);
            clicar de novo desce um nivel em direcao a parte clicada.
        */
        Vertex::GameObject* ChooseSelection(Vertex::GameObject& hit, const Vertex::GameObject* currentSelection);
    }
}
