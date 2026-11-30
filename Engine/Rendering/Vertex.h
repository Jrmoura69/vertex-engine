#pragma once

#include "../Math/Vector3.h"

namespace Vertex
{
    struct Vertex
    {
        Vector3 position;
        Vector3 normal;
        Vector3 color;

        float texCoordU;
        float texCoordV;

        // Esqueleto (animacao): ate 4 ossos movem cada vertice.
        // joints = numero do osso; weights = quanto cada um puxa (soma 1).
        // Pesos todos zero = vertice parado (malha comum).
        float joints[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float weights[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        Vertex()
            : position(0.0f, 0.0f, 0.0f),
              normal(0.0f, 1.0f, 0.0f),
              color(1.0f, 1.0f, 1.0f),
              texCoordU(0.0f),
              texCoordV(0.0f)
        {
        }

        Vertex(
            const Vector3& position,
            const Vector3& normal,
            const Vector3& color
        )
            : position(position),
              normal(normal),
              color(color),
              texCoordU(0.0f),
              texCoordV(0.0f)
        {
        }

        Vertex(
            const Vector3& position,
            const Vector3& normal,
            const Vector3& color,
            float texCoordU,
            float texCoordV
        )
            : position(position),
              normal(normal),
              color(color),
              texCoordU(texCoordU),
              texCoordV(texCoordV)
        {
        }
    };
}
