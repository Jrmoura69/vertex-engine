#pragma once

#include <cmath>

namespace Vertex
{
    struct Vector3
    {
        float x;
        float y;
        float z;

        Vector3();
        Vector3(float x, float y, float z);

        // Operadores
        Vector3 operator+(const Vector3& other) const;
        Vector3 operator-(const Vector3& other) const;
        Vector3 operator*(float scalar) const;
        Vector3 operator/(float scalar) const;
        Vector3 operator-() const;

        // Multiplicacao componente a componente (util para cores)
        Vector3 operator*(const Vector3& other) const;

        bool operator==(const Vector3& other) const;
        bool operator!=(const Vector3& other) const;

        Vector3& operator+=(const Vector3& other);
        Vector3& operator-=(const Vector3& other);
        Vector3& operator*=(float scalar);
        Vector3& operator/=(float scalar);

        // Operações matemáticas
        float Length() const;
        float LengthSquared() const;

        Vector3 Normalized() const;
        void Normalize();

        float Dot(const Vector3& other) const;

        Vector3 Cross(const Vector3& other) const;

        static Vector3 Lerp(const Vector3& a, const Vector3& b, float t);

        // Vetores comuns
        static Vector3 Zero();
        static Vector3 One();

        static Vector3 Up();
        static Vector3 Down();

        static Vector3 Right();
        static Vector3 Left();

        static Vector3 Forward();
        static Vector3 Back();
    };

    inline Vector3 operator*(float scalar, const Vector3& v)
    {
        return v * scalar;
    }

    constexpr float PI = 3.14159265358979323846f;

    inline float Radians(float degrees)
    {
        return degrees * (PI / 180.0f);
    }

    inline float Degrees(float radians)
    {
        return radians * (180.0f / PI);
    }
}