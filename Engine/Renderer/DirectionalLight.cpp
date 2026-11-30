#include "DirectionalLight.h"

namespace Vertex
{
    DirectionalLight::DirectionalLight()
        : direction(
              Vector3(-0.5f, -1.0f, -0.3f).Normalized()
          ),
          color(
              1.0f,
              1.0f,
              1.0f
          ),
          intensity(1.0f)
    {
    }

    DirectionalLight::~DirectionalLight()
    {
    }

    void DirectionalLight::SetDirection(
        const Vector3& newDirection
    )
    {
        // Direcao zero nao faz sentido: mantem a anterior.
        if (newDirection.LengthSquared() > 0.0f)
        {
            direction =
                newDirection.Normalized();
        }
    }

    const Vector3&
    DirectionalLight::GetDirection() const
    {
        return direction;
    }

    void DirectionalLight::SetColor(
        const Vector3& newColor
    )
    {
        color =
            newColor;
    }

    const Vector3&
    DirectionalLight::GetColor() const
    {
        return color;
    }

    void DirectionalLight::SetIntensity(
        float newIntensity
    )
    {
        if (newIntensity < 0.0f)
        {
            newIntensity = 0.0f;
        }

        intensity =
            newIntensity;
    }

    float DirectionalLight::GetIntensity() const
    {
        return intensity;
    }
}