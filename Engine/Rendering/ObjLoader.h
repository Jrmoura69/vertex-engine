#pragma once

#include <string>

#include "Model.h"

namespace Vertex
{
    /*
        Carrega modelos Wavefront .OBJ (exportados por Blender, Maya,
        3ds Max, sites de modelos gratuitos...).

        Suporta:
          - posicoes (v), UVs (vt) e normais (vn)
          - faces com 3, 4 ou mais lados (sao divididas em triangulos)
          - indices negativos (relativos)
          - varios materiais (usemtl) -> uma ModelPart por material
          - arquivo .mtl: cor (Kd), textura (map_Kd), brilho (Ns),
            e as extensoes PBR Pr (roughness) e Pm (metallic)
          - normais calculadas automaticamente quando o arquivo nao tem
            (suaves por padrao; "s off" no arquivo = faces retas)

        Nao suporta: animacao, curvas/superficies, mais de um UV.
        Para animacao sera preciso glTF (proximo passo do roteiro).

        No Blender, exporte com: Forward = -Z, Up = Y,
        "Triangulated Mesh" opcional, "Normals" e "UV" marcados.
    */
    namespace ObjLoader
    {
        bool Load(const std::string& path, Model& outModel);
    }
}
