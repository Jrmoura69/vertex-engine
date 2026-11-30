#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    namespace
    {
        // ~89 graus. Em exatamente 90 o LookAt fica indefinido.
        constexpr float MaxPitch = 1.55f;
    }

    Camera::Camera()
        : position(0.0f, 0.0f, 5.0f),
          rotation(0.0f, 0.0f, 0.0f),
          fov(60.0f),
          aspectRatio(16.0f / 9.0f),
          nearPlane(0.1f),
          farPlane(1000.0f)
    {
    }

    void Camera::SetPosition(const Vector3& newPosition)
    {
        position = newPosition;
    }

    void Camera::SetRotation(const Vector3& newRotation)
    {
        rotation = newRotation;
        ClampPitch();
    }

    void Camera::SetFOV(float newFOV)
    {
        fov = std::clamp(newFOV, 1.0f, 179.0f);
    }

    void Camera::SetAspectRatio(float aspect)
    {
        if (aspect > 0.0f)
        {
            aspectRatio = aspect;
        }
    }

    void Camera::SetNearPlane(float newNearPlane)
    {
        nearPlane = newNearPlane;
    }

    void Camera::SetFarPlane(float newFarPlane)
    {
        farPlane = newFarPlane;
    }

    const Vector3& Camera::GetPosition() const
    {
        return position;
    }

    const Vector3& Camera::GetRotation() const
    {
        return rotation;
    }

    float Camera::GetFOV() const
    {
        return fov;
    }

    float Camera::GetAspectRatio() const
    {
        return aspectRatio;
    }

    float Camera::GetNearPlane() const
    {
        return nearPlane;
    }

    float Camera::GetFarPlane() const
    {
        return farPlane;
    }

    Vector3 Camera::GetForward() const
    {
        const float pitch = rotation.x;
        const float yaw = rotation.y;

        return Vector3(
            std::cos(pitch) * std::sin(yaw),
            std::sin(pitch),
            -std::cos(pitch) * std::cos(yaw)
        ).Normalized();
    }

    Vector3 Camera::GetRight() const
    {
        return GetForward().Cross(Vector3::Up()).Normalized();
    }

    Vector3 Camera::GetUp() const
    {
        return GetRight().Cross(GetForward()).Normalized();
    }

    Matrix4 Camera::GetViewMatrix() const
    {
        return Matrix4::LookAt(
            position,
            position + GetForward(),
            Vector3::Up()
        );
    }

    Matrix4 Camera::GetProjectionMatrix() const
    {
        return Matrix4::Perspective(
            Radians(fov),
            aspectRatio,
            nearPlane,
            farPlane
        );
    }

    Vector3 Camera::GetRayDirection(float screenX, float screenY) const
    {
        const float halfHeight = std::tan(Radians(fov) * 0.5f);
        const float halfWidth = halfHeight * aspectRatio;

        return (GetForward() +
                GetRight() * (screenX * halfWidth) +
                GetUp() * (screenY * halfHeight)).Normalized();
    }

    void Camera::LookAt(const Vector3& target)
    {
        const Vector3 direction = (target - position).Normalized();

        if (direction.LengthSquared() == 0.0f)
        {
            return;
        }

        rotation.y = std::atan2(direction.x, -direction.z);
        rotation.x = std::asin(std::clamp(direction.y, -1.0f, 1.0f));

        ClampPitch();
    }

    void Camera::ClampPitch()
    {
        rotation.x = std::clamp(rotation.x, -MaxPitch, MaxPitch);
    }
}
