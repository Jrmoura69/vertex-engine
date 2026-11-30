#pragma once

/*
    ================================================================
    Prefabs ligados (como na Unity)
    ================================================================

    Uma copia de um prefab fica LIGADA ao arquivo .vprefab:

      - a raiz da copia guarda o caminho do arquivo (GetPrefabSource);
      - cada objeto guarda o numero dele dentro do prefab (GetPrefabNode),
        que nao muda entre salvamentos;
      - o que foi mudado na copia vira "override": uma lista de campos do
        arquivo ("material.color", "collider.halfExtents", "properties.vida"...)
        guardada no proprio objeto (GetPrefabOverrides) e na cena.

    Quando o prefab muda, Sync() remonta a copia a partir do arquivo novo e
    poe por cima so os overrides. Assim mudar a cor no prefab muda todas as
    copias, menos a que teve a cor trocada a mao.

    A posicao, o giro, o nome e o ligado/desligado da RAIZ sao sempre da
    copia (cada caixote fica num lugar). O tamanho da raiz segue o prefab,
    a nao ser que tenha sido mudado na copia.

    Objetos acrescentados na copia (numero 0) continuam nela. Objetos que
    sairam do prefab saem das copias.

    Fluxo do editor:
      1. RefreshOverrides(copia, textoDoPrefabAtual)   -- antes de mudar o arquivo
      2. grava o arquivo novo (MakePrefabText / ApplyText)
      3. Sync(copia, textoNovo)                        -- em todas as copias

    Prefab dentro de prefab nao e suportado: ao gravar, a ligacao interna vira
    objetos comuns.
*/

#include "Scenes/SceneSerializer.h"
#include <string>
#include <vector>

namespace Vertex
{
    class Scene;
    class GameObject;

    namespace Prefabs
    {
        // Sobe ate a raiz da copia (o objeto com GetPrefabSource). nullptr = nao e copia.
        GameObject* FindInstanceRoot(GameObject& object);
        const GameObject* FindInstanceRoot(const GameObject& object);

        // Todas as raizes de copias deste prefab na cena.
        std::vector<GameObject*> FindInstances(Scene& scene, const std::string& source);

        // Da numero (prefabNode) aos objetos que ainda nao tem (ou repetidos).
        void AssignNodes(Scene& scene, GameObject& root);

        // Texto do arquivo .vprefab feito a partir de 'root' e dos filhos
        // (com os numeros; sem ligacao nem overrides).
        std::string MakePrefabText(Scene& scene, GameObject& root);

        // "Aplicar": o texto novo do prefab a partir da copia, mas com a
        // posicao/giro/tamanho/nome da raiz que o prefab ja tinha.
        std::string ApplyText(Scene& scene, GameObject& instanceRoot, const std::string& currentPrefabText);

        // Compara a copia com o prefab e guarda os overrides em cada objeto.
        // Devolve quantos campos foram mudados (sem contar o lugar da raiz).
        int RefreshOverrides(Scene& scene, GameObject& instanceRoot, const std::string& prefabText);

        // Quantos overrides a copia tem guardados (sem o lugar da raiz).
        int CountOverrides(const Scene& scene, const GameObject& instanceRoot);

        // Remonta a copia a partir do prefab + overrides guardados.
        // Devolve a raiz nova (a antiga deixa de existir) ou nullptr se o
        // texto do prefab estiver quebrado (a copia fica como estava).
        GameObject* Sync(Scene& scene, GameObject& instanceRoot, const std::string& prefabText, AssetProvider& assets);

        // "Reverter": joga fora os overrides (menos o lugar da raiz) e remonta.
        GameObject* Revert(Scene& scene, GameObject& instanceRoot, const std::string& prefabText, AssetProvider& assets);

        // "Desfazer ligacao": vira objetos comuns.
        void Unlink(Scene& scene, GameObject& instanceRoot);

        // Usado nos testes: os campos de 'a' que diferem de 'b' ("x.y.z").
        std::vector<std::string> DiffFields(const std::string& jsonA, const std::string& jsonB);
    }
}
