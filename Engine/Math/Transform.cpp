#include "Transform.h"

namespace Vertex
{
    Transform::Transform()
        : position(0.0f, 0.0f, 0.0f),
          rotation(0.0f, 0.0f, 0.0f),
          scale(1.0f, 1.0f, 1.0f)
    {
    }

    Matrix4 Transform::GetRotationMatrix() const
    {
        return Matrix4::RotationY(rotation.y) *
               Matrix4::RotationX(rotation.x) *
               Matrix4::RotationZ(rotation.z);
    }

    Matrix4 Transform::GetMatrix() const
    {
        return Matrix4::Translation(position) *
               GetRotationMatrix() *
               Matrix4::Scale(scale);
    }

    Matrix4 Transform::GetNormalMatrix() const
    {
        // inverse(transpose(R * S)) = R * S^-1  (R e ortogonal)
        auto safeInverse = [](float value)
        {
            return value != 0.0f ? 1.0f / value : 0.0f;
        };

        const Vector3 inverseScale(
            safeInverse(scale.x),
            safeInverse(scale.y),
            safeInverse(scale.z)
        );

        return GetRotationMatrix() * Matrix4::Scale(inverseScale);
    }

    Vector3 Transform::GetForward() const
    {
        return GetRotationMatrix().TransformDirection(Vector3::Forward()).Normalized();
    }

    Vector3 Transform::GetRight() const
    {
        return GetRotationMatrix().TransformDirection(Vector3::Right()).Normalized();
    }

    Vector3 Transform::GetUp() const
    {
        return GetRotationMatrix().TransformDirection(Vector3::Up()).Normalized();
    }

    void Transform::Translate(const Vector3& offset)
    {
        position += offset;
    }

    void Transform::Rotate(const Vector3& rotationOffset)
    {
        rotation += rotationOffset;
    }

    void Transform::SetPosition(const Vector3& newPosition)
    {
        position = newPosition;
    }

    void Transform::SetRotation(const Vector3& newRotation)
    {
        rotation = newRotation;
    }

    void Transform::SetScale(const Vector3& newScale)
    {
        scale = newScale;
    }
}
