#pragma once

#include "Mesh.h"

/*
    Versoes mais simples de uma malha para o LOD (nivel de detalhe).

    Junta os vertices proximos numa grade (agrupamento de vertices) e tira
    os triangulos que somem. A grade e ajustada ate chegar perto da fracao
    de triangulos pedida. Cantos vivos ficam (vertices com normais muito
    diferentes nao se juntam).

        Mesh media = MeshSimplify::Simplify(malha, 0.5f);  // ~metade dos triangulos
*/
namespace Vertex
{
    namespace MeshSimplify
    {
        Mesh Simplify(const Mesh& source, float targetRatio);
    }
}
