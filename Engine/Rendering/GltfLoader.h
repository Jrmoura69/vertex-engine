#pragma once

#include <string>

#include "Model.h"

namespace Vertex
{
    /*
        Carrega modelos glTF 2.0 (usa a biblioteca cgltf):
          - .gltf (texto + arquivo .bin + imagens ao lado)
          - .glb  (tudo num arquivo so, inclusive as texturas)

        E o formato mais comum hoje (Blender, Sketchfab, sites de
        modelos gratuitos exportam direto).

        Suporta:
          - toda a hierarquia de nos, com posicao/rotacao/escala
          - materiais PBR: cor base, metallic, roughness, textura de cor,
            normal map, mapa de metal/aspereza, brilho (emissive, com
            KHR_materials_emissive_strength), transparencia (MASK/BLEND)
            e dois lados
          - texturas externas e embutidas (GLB)
          - cores por vertice, normais (calculadas se faltarem)
          - esqueleto (o primeiro "skin" do arquivo, ate 100 ossos) e
            as animacoes dele (Idle, Walk...); pecas presas a um osso
            (ex.: espada na mao) acompanham esse osso

        Ainda NAO suporta: animacao de objetos sem esqueleto, morph
        targets, oclusao (AO), cameras/luzes do arquivo, compressao Draco.
    */
    namespace GltfLoader
    {
        bool Load(const std::string& path, Model& outModel);
    }
}
