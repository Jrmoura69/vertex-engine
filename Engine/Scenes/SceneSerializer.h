#pragma once

#include <string>

class Texture;

namespace Vertex
{
    class Scene;
    class GameObject;
    class Material;
    struct Model;

    /*
        Quem carrega texturas e modelos para o leitor de cenas.
        O Engine implementa isto (com cache); os testes usam uma versao
        sem GPU.
    */
    class AssetProvider
    {
    public:
        virtual ~AssetProvider() = default;

        // nullptr se nao conseguir (o leitor avisa e segue sem a textura).
        virtual Texture* LoadTexture(const std::string& path) = 0;

        // srgb = false para texturas de "dados" (normal map, metal/aspereza).
        virtual Texture* LoadTexture(const std::string& path, bool srgb)
        {
            (void)srgb;
            return LoadTexture(path);
        }

        virtual const Model* LoadModel(const std::string& path) = 0;
    };

    /*
        ================================================================
        Cenas e prefabs em arquivo (JSON)
        ================================================================

        Cena (.vscene): ambiente, camera, sol e todos os objetos.
        Prefab (.vprefab): um objeto com os filhos, para criar copias
        (inimigo, moeda, caixote...).

        O arquivo e texto e pode ser editado no Bloco de Notas:

            {
              "format": "vertex-scene",
              "version": 1,
              "environment": { "background": [0.4, 0.5, 0.6], ... },
              "camera": { "position": [0, 4, 9], "rotation": [-17, 0, 0], ... },
              "sun": { "direction": [0.6, -1, -0.45], "intensity": 2.4, ... },
              "objects": [
                {
                  "id": 1,
                  "name": "Chao",
                  "transform": { "position": [0, 0, 0], "rotation": [0, 0, 0], "scale": [1, 1, 1] },
                  "mesh": { "primitive": "plane", "size": 24 },
                  "material": { "color": [0.3, 0.3, 0.35], "roughness": 0.9 },
                  "collider": { "shape": "box", "halfExtents": [12, 0.5, 12], "offset": [0, -0.5, 0] }
                },
                {
                  "id": 2,
                  "name": "Casa",
                  "parent": 0,
                  "mesh": { "model": "Assets/Models/house.obj", "part": "Walls" },
                  "behaviors": [ "Girar" ],
                  "properties": { "velocidade": 2.0 }
                }
              ]
            }

        Rotacoes ficam em GRAUS no arquivo (no codigo sao radianos).

        O que NAO vai para o arquivo:
          - codigo (SetUpdateCallback, SetOnCollisionEnter...): use
            comportamentos registrados (Scene::RegisterBehavior), que
            ficam salvos pelo nome;
          - malhas montadas a mao no codigo (MeshSource::Custom).

        Arquivo com erro: carregar devolve false e a cena atual NAO e
        apagada. Campo com tipo errado ou desconhecido: avisa e usa o
        valor padrao.
    */
    namespace SceneSerializer
    {
        // Sobe quando o formato mudar; arquivos antigos continuam abrindo.
        constexpr int FormatVersion = 1;

        std::string SaveSceneToString(const Scene& scene);
        bool SaveScene(const Scene& scene, const std::string& path);

        bool LoadSceneFromString(
            Scene& scene,
            const std::string& text,
            AssetProvider& assets,
            const std::string& label = "cena"
        );

        bool LoadScene(Scene& scene, const std::string& path, AssetProvider& assets);

        // Prefab = o objeto 'root' e todos os descendentes dele.
        std::string SavePrefabToString(const Scene& scene, const GameObject& root);
        bool SavePrefab(const Scene& scene, const GameObject& root, const std::string& path);

        // Cria uma copia do prefab na cena e devolve o objeto principal
        // (nullptr se o arquivo nao puder ser lido).
        GameObject* InstantiatePrefabFromString(
            Scene& scene,
            const std::string& text,
            AssetProvider& assets,
            const std::string& label = "prefab"
        );

        GameObject* InstantiatePrefab(Scene& scene, const std::string& path, AssetProvider& assets);

        // Material em arquivo (.vmat): cor, metal, aspereza, texturas,
        // relevo, brilho e transparencia. Aplicar = copiar para o objeto.
        // Carregar NAO liga o material ao arquivo: o editor faz isso com
        // Material::SetAssetSource (a cena guarda o caminho em "asset").
        std::string SaveMaterialToString(const Material& material);
        bool LoadMaterialFromString(GameObject& object, const std::string& text, AssetProvider& assets,
                                    const std::string& label = "material");
        bool LoadMaterialInto(Material& material, const std::string& text, AssetProvider& assets,
                              const std::string& label = "material");
    }
}
