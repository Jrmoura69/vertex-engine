#pragma once

#include "Vector3.h"
#include "Matrix4.h"

namespace Vertex
{
    /*
        Posicao, rotacao e escala de um objeto.

        rotation esta em RADIANOS (angulos de Euler: x = pitch,
        y = yaw, z = roll). Use Radians(graus) para converter.
        Ordem aplicada: escala -> Z -> X -> Y -> translacao.
    */
    class Transform
    {
    public:
        Transform();

        Vector3 position;
        Vector3 rotation;
        Vector3 scale;

        Matrix4 GetMatrix() const;

        // Matriz para transformar normais. Diferente de GetMatrix()
        // quando a escala nao e uniforme (ex.: escala 4, 1, 4) — usar
        // a matriz do modelo nesse caso deixa a iluminacao errada.
        Matrix4 GetNormalMatrix() const;

        Vector3 GetForward() const; // -Z local
        Vector3 GetRight() const;   // +X local
        Vector3 GetUp() const;      // +Y local

        void Translate(const Vector3& offset);
        void Rotate(const Vector3& rotationOffset);
        void SetPosition(const Vector3& newPosition);
        void SetRotation(const Vector3& newRotation);
        void SetScale(const Vector3& newScale);

    private:
        Matrix4 GetRotationMatrix() const;
    };
}
