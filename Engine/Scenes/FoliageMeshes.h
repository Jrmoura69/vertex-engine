#pragma once

#include "Terrain.h"
#include "../Rendering/Mesh.h"

namespace Vertex
{
    /*
        Malhas prontas da folhagem (feitas no codigo, com cor nos vertices,
        sem textura): tufo de grama, pinheiro, arvore, arbusto, pedra e flores.
        outHeight = altura da malha (o vento balanca mais em cima).
    */
    Mesh BuildFoliageMesh(Terrain::FoliageShape shape, float& outHeight);
}
