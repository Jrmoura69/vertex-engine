#pragma once

#include "Matrix4.h"
#include "Vector3.h"

namespace Vertex
{
    /*
        Frustum: o "tronco de piramide" que a camera enxerga (6 planos).
        Serve para nao desenhar o que esta fora da tela (frustum culling).

            Frustum f = Frustum::FromMatrix(projecao * vista);
            if (f.IntersectsBox(minMundo, maxMundo)) desenha();

        Funciona com qualquer matriz de projecao no estilo OpenGL (z de -1
        a 1): camera em perspectiva, sombra ortografica do sol, spots e as
        faces das lampadas.
    */
    struct Frustum
    {
        // Plano: normal (x, y, z) apontando para dentro e distancia w.
        struct Plane
        {
            float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
            float Distance(const Vector3& p) const { return x * p.x + y * p.y + z * p.z + w; }
        };

        Plane planes[6];   // esquerda, direita, baixo, cima, perto, longe

        static Frustum FromMatrix(const Matrix4& viewProjection);

        // A caixa (alinhada aos eixos do mundo) encosta no frustum? Conservador:
        // pode dizer "sim" para caixas perto dos cantos, nunca "nao" para uma visivel.
        bool IntersectsBox(const Vector3& min, const Vector3& max) const;
        bool IntersectsSphere(const Vector3& center, float radius) const;

        // Caixa local de um objeto -> caixa no mundo (passando a matriz do objeto).
        static void TransformBox(const Matrix4& world, const Vector3& localMin, const Vector3& localMax,
                                 Vector3& outMin, Vector3& outMax);
    };
}
