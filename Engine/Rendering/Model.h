#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Mesh.h"
#include "Material.h"
#include "../Animation/Animation.h"

namespace Vertex
{
    /*
        Um pedaco do modelo: tudo que usa o MESMO material.
        Ex.: uma casa pode ter as partes "paredes" e "telhado".
    */
    struct ModelPart
    {
        std::string name; // nome do material no arquivo

        Mesh mesh;

        Vector3 baseColor = Vector3(1.0f, 1.0f, 1.0f);
        float metallic = 0.0f;
        float roughness = 0.6f;

        // Caminho da textura de cor (vazio = sem textura).
        std::string texturePath;

        // Textura embutida no proprio arquivo do modelo (.glb): os bytes
        // do PNG/JPG. Nesse caso texturePath e so um nome unico
        // ("modelo.glb#image0") usado como chave de cache.
        std::shared_ptr<std::vector<unsigned char>> textureData;

        // Outras texturas (caminho de arquivo ou "modelo.glb#imageN").
        std::string normalTexturePath;
        float normalScale = 1.0f;
        std::string metalRoughTexturePath;   // verde = aspereza, azul = metal
        std::string emissiveTexturePath;
        Vector3 emissive = Vector3(0.0f, 0.0f, 0.0f);
        float emissiveStrength = 1.0f;

        // Transparencia
        float alpha = 1.0f;
        AlphaMode alphaMode = AlphaMode::Opaque;
        float alphaCutoff = 0.5f;
        bool doubleSided = false;
    };

    /*
        Modelo 3D carregado de arquivo (dados na CPU).
        Para coloca-lo na cena use Engine::SpawnModel().
    */
    struct Model
    {
        std::vector<ModelPart> parts;

        // Pecas juntadas por material, como os modelos eram importados antes
        // de separar as pecas que dividem material (rodas com o mesmo "pneu").
        // Nao aparecem ao soltar o modelo; so atendem cenas antigas que
        // apontam para elas pelo nome.
        std::vector<ModelPart> mergedParts;

        // Imagens guardadas dentro do arquivo (.glb): "modelo.glb#image3" -> bytes.
        std::unordered_map<std::string, std::shared_ptr<std::vector<unsigned char>>> embeddedImages;

        // Esqueleto + animacoes (nullptr = modelo parado).
        std::shared_ptr<const AnimationSet> animation;

        // Caixa que envolve o modelo (util para centralizar/escalar).
        Vector3 boundsMin;
        Vector3 boundsMax;

        bool IsEmpty() const;

        Vector3 GetCenter() const;
        Vector3 GetSize() const;

        size_t GetVertexCount() const;
        size_t GetTriangleCount() const;
    };
}
