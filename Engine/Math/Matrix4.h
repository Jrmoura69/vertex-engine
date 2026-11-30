#pragma once

#include "Vector3.h"

namespace Vertex
{
    struct Matrix4
    {
        float m[16];

        Matrix4();

        static Matrix4 Identity();

        static Matrix4 Translation(const Vector3& position);

        static Matrix4 Scale(const Vector3& scale);

        static Matrix4 RotationX(float radians);
        static Matrix4 RotationY(float radians);
        static Matrix4 RotationZ(float radians);

        static Matrix4 Perspective(
            float fovRadians,
            float aspect,
            float nearPlane,
            float farPlane
        );

        static Matrix4 Orthographic(
            float left,
            float right,
            float bottom,
            float top,
            float nearPlane,
            float farPlane
        );

        static Matrix4 LookAt(
            const Vector3& eye,
            const Vector3& target,
            const Vector3& up
        );

        Matrix4 operator*(const Matrix4& other) const;

        Matrix4 Transposed() const;

        // Matriz inversa (desfaz a transformacao). Matriz sem inversa
        // (escala zero) devolve a identidade.
        Matrix4 Inverse() const;

        // Ponteiro para os 16 floats (coluna por coluna, padrao OpenGL)
        const float* Data() const { return m; }

        Vector3 TransformPoint(const Vector3& point) const;
        Vector3 TransformDirection(const Vector3& direction) const;
    };
}