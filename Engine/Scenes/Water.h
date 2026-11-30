#pragma once

#include "../Math/Vector3.h"

namespace Vertex
{
    class Mesh;

    /*
        Agua: um plano com ondas, transparencia, reflexo do ceu e espuma
        na beira. Fica na altura do objeto; o terreno acima da agua
        esconde o resto, entao lagos e rios "enchem" sozinhos.

        Use:  GameObject& lago = scene.CreateGameObject("Lago");
              lago.AddWater().size = 60;  lago.RebuildWaterMesh();
    */
    struct Water
    {
        float size = 40.0f;                                // metros por lado
        Vector3 shallowColor = Vector3(0.10f, 0.55f, 0.58f); // perto da beira
        Vector3 deepColor = Vector3(0.02f, 0.13f, 0.22f);    // no fundo
        float clarity = 3.0f;          // metros que se enxerga dentro da agua
        float waveHeight = 0.12f;      // metros
        float waveScale = 7.0f;        // tamanho das ondas (metros)
        float waveSpeed = 1.0f;
        float reflection = 1.0f;       // 0 a 1: quanto reflete o ceu
        float foam = 0.6f;             // 0 a 1: espuma na beira

        // Altura das ondas (sem a altura do objeto) no ponto (x, z) do mundo.
        // E a mesma conta do shader (basic.vert).
        float WaveOffset(float worldX, float worldZ, float time) const;

        // Malha: grade quadrada com pontos a cada ~0,75 m (as ondas mexem neles).
        void BuildMesh(Mesh& outMesh) const;
    };
}
