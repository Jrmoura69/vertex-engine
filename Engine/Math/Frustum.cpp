#include "Frustum.h"

#include <cmath>

namespace Vertex
{
    Frustum Frustum::FromMatrix(const Matrix4& matrix)
    {
        // Matriz guardada por colunas (como o OpenGL): linha i = m[i], m[4+i], m[8+i], m[12+i].
        const float* m = matrix.m;
        auto row = [m](int i, float out[4]) { out[0] = m[i]; out[1] = m[4 + i]; out[2] = m[8 + i]; out[3] = m[12 + i]; };

        float r0[4], r1[4], r2[4], r3[4];
        row(0, r0); row(1, r1); row(2, r2); row(3, r3);

        Frustum f;
        auto set = [](Plane& p, const float a[4], const float b[4], float sign)
        {
            p.x = a[0] + sign * b[0];
            p.y = a[1] + sign * b[1];
            p.z = a[2] + sign * b[2];
            p.w = a[3] + sign * b[3];
            const float length = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            if (length > 0.0f)
            {
                p.x /= length; p.y /= length; p.z /= length; p.w /= length;
            }
        };

        set(f.planes[0], r3, r0, 1.0f);    // esquerda:  w + x >= 0
        set(f.planes[1], r3, r0, -1.0f);   // direita:   w - x >= 0
        set(f.planes[2], r3, r1, 1.0f);    // baixo
        set(f.planes[3], r3, r1, -1.0f);   // cima
        set(f.planes[4], r3, r2, 1.0f);    // perto (z de -1 a 1)
        set(f.planes[5], r3, r2, -1.0f);   // longe
        return f;
    }

    bool Frustum::IntersectsBox(const Vector3& min, const Vector3& max) const
    {
        for (const Plane& p : planes)
        {
            // O canto mais "para dentro" deste plano: se ele esta fora, a caixa toda esta.
            const Vector3 corner(p.x >= 0.0f ? max.x : min.x, p.y >= 0.0f ? max.y : min.y, p.z >= 0.0f ? max.z : min.z);
            if (p.Distance(corner) < 0.0f)
            {
                return false;
            }
        }
        return true;
    }

    bool Frustum::IntersectsSphere(const Vector3& center, float radius) const
    {
        for (const Plane& p : planes)
        {
            if (p.Distance(center) < -radius)
            {
                return false;
            }
        }
        return true;
    }

    void Frustum::TransformBox(const Matrix4& world, const Vector3& localMin, const Vector3& localMax, Vector3& outMin, Vector3& outMax)
    {
        // Centro transformado + meia-largura pela matriz em valor absoluto
        // (a caixa que envolve a caixa girada).
        const Vector3 center = (localMin + localMax) * 0.5f;
        const Vector3 half = (localMax - localMin) * 0.5f;
        const float* m = world.m;

        const Vector3 c(m[0] * center.x + m[4] * center.y + m[8] * center.z + m[12],
                        m[1] * center.x + m[5] * center.y + m[9] * center.z + m[13],
                        m[2] * center.x + m[6] * center.y + m[10] * center.z + m[14]);
        const Vector3 e(std::fabs(m[0]) * half.x + std::fabs(m[4]) * half.y + std::fabs(m[8]) * half.z,
                        std::fabs(m[1]) * half.x + std::fabs(m[5]) * half.y + std::fabs(m[9]) * half.z,
                        std::fabs(m[2]) * half.x + std::fabs(m[6]) * half.y + std::fabs(m[10]) * half.z);
        outMin = c - e;
        outMax = c + e;
    }
}
