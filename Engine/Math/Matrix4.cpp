#include "Matrix4.h"

#include <cmath>

namespace Vertex
{
    Matrix4::Matrix4()
    {
        for (int i = 0; i < 16; ++i)
            m[i] = 0.0f;
    }

    Matrix4 Matrix4::Identity()
    {
        Matrix4 result;

        result.m[0] = 1.0f;
        result.m[5] = 1.0f;
        result.m[10] = 1.0f;
        result.m[15] = 1.0f;

        return result;
    }

    Matrix4 Matrix4::Translation(const Vector3& position)
    {
        Matrix4 result = Identity();

        result.m[12] = position.x;
        result.m[13] = position.y;
        result.m[14] = position.z;

        return result;
    }

    Matrix4 Matrix4::Scale(const Vector3& scale)
    {
        Matrix4 result = Identity();

        result.m[0] = scale.x;
        result.m[5] = scale.y;
        result.m[10] = scale.z;

        return result;
    }

    Matrix4 Matrix4::RotationX(float radians)
    {
        Matrix4 result = Identity();

        float c = std::cos(radians);
        float s = std::sin(radians);

        result.m[5] = c;
        result.m[6] = s;
        result.m[9] = -s;
        result.m[10] = c;

        return result;
    }

    Matrix4 Matrix4::RotationY(float radians)
    {
        Matrix4 result = Identity();

        float c = std::cos(radians);
        float s = std::sin(radians);

        result.m[0] = c;
        result.m[2] = -s;
        result.m[8] = s;
        result.m[10] = c;

        return result;
    }

    Matrix4 Matrix4::RotationZ(float radians)
    {
        Matrix4 result = Identity();

        float c = std::cos(radians);
        float s = std::sin(radians);

        result.m[0] = c;
        result.m[1] = s;
        result.m[4] = -s;
        result.m[5] = c;

        return result;
    }

    Matrix4 Matrix4::Perspective(
        float fovRadians,
        float aspect,
        float nearPlane,
        float farPlane
    )
    {
        Matrix4 result;

        float tanHalfFov = std::tan(fovRadians * 0.5f);

        result.m[0] = 1.0f / (aspect * tanHalfFov);
        result.m[5] = 1.0f / tanHalfFov;

        result.m[10] =
            -(farPlane + nearPlane) /
            (farPlane - nearPlane);

        result.m[11] = -1.0f;

        result.m[14] =
            -(2.0f * farPlane * nearPlane) /
            (farPlane - nearPlane);

        return result;
    }

    Matrix4 Matrix4::Orthographic(
        float left,
        float right,
        float bottom,
        float top,
        float nearPlane,
        float farPlane
    )
    {
        Matrix4 result = Identity();

        result.m[0] = 2.0f / (right - left);
        result.m[5] = 2.0f / (top - bottom);
        result.m[10] = -2.0f / (farPlane - nearPlane);

        result.m[12] = -(right + left) / (right - left);
        result.m[13] = -(top + bottom) / (top - bottom);
        result.m[14] = -(farPlane + nearPlane) / (farPlane - nearPlane);

        return result;
    }

    Matrix4 Matrix4::LookAt(
        const Vector3& eye,
        const Vector3& target,
        const Vector3& up
    )
    {
        Vector3 forward =
            (target - eye).Normalized();

        // Se 'forward' for paralelo a 'up' o produto vetorial da zero
        // e a matriz vira NaN (ex.: olhar reto para cima/baixo).
        Vector3 safeUp = up;

        if (std::fabs(forward.Dot(up.Normalized())) > 0.999f)
        {
            safeUp = std::fabs(forward.y) > 0.9f
                ? Vector3(0.0f, 0.0f, -1.0f)
                : Vector3(0.0f, 1.0f, 0.0f);
        }

        Vector3 right =
            forward.Cross(safeUp).Normalized();

        Vector3 realUp =
            right.Cross(forward);

        Matrix4 result = Identity();

        result.m[0] = right.x;
        result.m[1] = realUp.x;
        result.m[2] = -forward.x;

        result.m[4] = right.y;
        result.m[5] = realUp.y;
        result.m[6] = -forward.y;

        result.m[8] = right.z;
        result.m[9] = realUp.z;
        result.m[10] = -forward.z;

        result.m[12] = -right.Dot(eye);
        result.m[13] = -realUp.Dot(eye);
        result.m[14] = forward.Dot(eye);

        return result;
    }

    Matrix4 Matrix4::operator*(const Matrix4& other) const
    {
        Matrix4 result;

        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                result.m[column * 4 + row] =
                    m[0 * 4 + row] * other.m[column * 4 + 0] +
                    m[1 * 4 + row] * other.m[column * 4 + 1] +
                    m[2 * 4 + row] * other.m[column * 4 + 2] +
                    m[3 * 4 + row] * other.m[column * 4 + 3];
            }
        }

        return result;
    }

    Matrix4 Matrix4::Transposed() const
    {
        Matrix4 result;

        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                result.m[column * 4 + row] = m[row * 4 + column];
            }
        }

        return result;
    }

    Matrix4 Matrix4::Inverse() const
    {
        // Inversa geral por cofatores (formula classica do MESA/GLU).
        const float* a = m;
        float inv[16];

        inv[0] = a[5]*a[10]*a[15] - a[5]*a[11]*a[14] - a[9]*a[6]*a[15] + a[9]*a[7]*a[14] + a[13]*a[6]*a[11] - a[13]*a[7]*a[10];
        inv[4] = -a[4]*a[10]*a[15] + a[4]*a[11]*a[14] + a[8]*a[6]*a[15] - a[8]*a[7]*a[14] - a[12]*a[6]*a[11] + a[12]*a[7]*a[10];
        inv[8] = a[4]*a[9]*a[15] - a[4]*a[11]*a[13] - a[8]*a[5]*a[15] + a[8]*a[7]*a[13] + a[12]*a[5]*a[11] - a[12]*a[7]*a[9];
        inv[12] = -a[4]*a[9]*a[14] + a[4]*a[10]*a[13] + a[8]*a[5]*a[14] - a[8]*a[6]*a[13] - a[12]*a[5]*a[10] + a[12]*a[6]*a[9];
        inv[1] = -a[1]*a[10]*a[15] + a[1]*a[11]*a[14] + a[9]*a[2]*a[15] - a[9]*a[3]*a[14] - a[13]*a[2]*a[11] + a[13]*a[3]*a[10];
        inv[5] = a[0]*a[10]*a[15] - a[0]*a[11]*a[14] - a[8]*a[2]*a[15] + a[8]*a[3]*a[14] + a[12]*a[2]*a[11] - a[12]*a[3]*a[10];
        inv[9] = -a[0]*a[9]*a[15] + a[0]*a[11]*a[13] + a[8]*a[1]*a[15] - a[8]*a[3]*a[13] - a[12]*a[1]*a[11] + a[12]*a[3]*a[9];
        inv[13] = a[0]*a[9]*a[14] - a[0]*a[10]*a[13] - a[8]*a[1]*a[14] + a[8]*a[2]*a[13] + a[12]*a[1]*a[10] - a[12]*a[2]*a[9];
        inv[2] = a[1]*a[6]*a[15] - a[1]*a[7]*a[14] - a[5]*a[2]*a[15] + a[5]*a[3]*a[14] + a[13]*a[2]*a[7] - a[13]*a[3]*a[6];
        inv[6] = -a[0]*a[6]*a[15] + a[0]*a[7]*a[14] + a[4]*a[2]*a[15] - a[4]*a[3]*a[14] - a[12]*a[2]*a[7] + a[12]*a[3]*a[6];
        inv[10] = a[0]*a[5]*a[15] - a[0]*a[7]*a[13] - a[4]*a[1]*a[15] + a[4]*a[3]*a[13] + a[12]*a[1]*a[7] - a[12]*a[3]*a[5];
        inv[14] = -a[0]*a[5]*a[14] + a[0]*a[6]*a[13] + a[4]*a[1]*a[14] - a[4]*a[2]*a[13] - a[12]*a[1]*a[6] + a[12]*a[2]*a[5];
        inv[3] = -a[1]*a[6]*a[11] + a[1]*a[7]*a[10] + a[5]*a[2]*a[11] - a[5]*a[3]*a[10] - a[9]*a[2]*a[7] + a[9]*a[3]*a[6];
        inv[7] = a[0]*a[6]*a[11] - a[0]*a[7]*a[10] - a[4]*a[2]*a[11] + a[4]*a[3]*a[10] + a[8]*a[2]*a[7] - a[8]*a[3]*a[6];
        inv[11] = -a[0]*a[5]*a[11] + a[0]*a[7]*a[9] + a[4]*a[1]*a[11] - a[4]*a[3]*a[9] - a[8]*a[1]*a[7] + a[8]*a[3]*a[5];
        inv[15] = a[0]*a[5]*a[10] - a[0]*a[6]*a[9] - a[4]*a[1]*a[10] + a[4]*a[2]*a[9] + a[8]*a[1]*a[6] - a[8]*a[2]*a[5];

        const float determinant = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];

        if (determinant > -1e-12f && determinant < 1e-12f)
        {
            return Identity();
        }

        const float scale = 1.0f / determinant;

        Matrix4 result;

        for (int i = 0; i < 16; ++i)
        {
            result.m[i] = inv[i] * scale;
        }

        return result;
    }

    Vector3 Matrix4::TransformPoint(const Vector3& point) const
    {
        float x =
            m[0] * point.x +
            m[4] * point.y +
            m[8] * point.z +
            m[12];

        float y =
            m[1] * point.x +
            m[5] * point.y +
            m[9] * point.z +
            m[13];

        float z =
            m[2] * point.x +
            m[6] * point.y +
            m[10] * point.z +
            m[14];

        float w =
            m[3] * point.x +
            m[7] * point.y +
            m[11] * point.z +
            m[15];

        if (w != 0.0f && w != 1.0f)
        {
            x /= w;
            y /= w;
            z /= w;
        }

        return Vector3(x, y, z);
    }

    Vector3 Matrix4::TransformDirection(
        const Vector3& direction
    ) const
    {
        return Vector3(
            m[0] * direction.x +
            m[4] * direction.y +
            m[8] * direction.z,

            m[1] * direction.x +
            m[5] * direction.y +
            m[9] * direction.z,

            m[2] * direction.x +
            m[6] * direction.y +
            m[10] * direction.z
        );
    }
}