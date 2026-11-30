#pragma once

#include "../Math/Vector3.h"
#include "../Math/Matrix4.h"

namespace Vertex
{
    /*
        Camera em perspectiva.

        rotation em RADIANOS: x = pitch (olhar cima/baixo),
                              y = yaw   (olhar esquerda/direita).
        Com rotation = (0, 0, 0) a camera olha para -Z.
        O FOV e em GRAUS (vertical).
    */
    class Camera
    {
    public:
        Camera();

        void SetPosition(const Vector3& position);
        void SetRotation(const Vector3& rotation);

        void SetFOV(float fovDegrees);
        void SetAspectRatio(float aspect);
        void SetNearPlane(float nearPlane);
        void SetFarPlane(float farPlane);

        const Vector3& GetPosition() const;
        const Vector3& GetRotation() const;

        float GetFOV() const;
        float GetAspectRatio() const;
        float GetNearPlane() const;
        float GetFarPlane() const;

        Vector3 GetForward() const;
        Vector3 GetRight() const;
        Vector3 GetUp() const;

        Matrix4 GetViewMatrix() const;
        Matrix4 GetProjectionMatrix() const;

        /*
            Direcao de um raio saindo da camera por um ponto da tela.
            x e y vao de -1 a 1 (centro = 0, 0; direita = +1; CIMA = +1).
            Use com scene.Raycast para clicar em objetos ou mirar:

                dir = camera.GetRayDirection(0, 0);  // centro (mira de FPS)
        */
        Vector3 GetRayDirection(float screenX, float screenY) const;

        void LookAt(
            const Vector3& target
        );

    private:
        void ClampPitch();

        Vector3 position;
        Vector3 rotation;

        float fov;
        float aspectRatio;
        float nearPlane;
        float farPlane;
    };
}
