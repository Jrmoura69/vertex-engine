#pragma once

#include "../Math/Vector3.h"

namespace Vertex
{
    /*
        Luz direcional (sol).

        CONVENCAO: 'direction' e a direcao em que os raios de luz
        VIAJAM, ou seja, de onde a luz vem PARA onde ela vai.
        Ex.: (0, -1, 0) = sol a pino, iluminando de cima para baixo.

        Antes, o shader tratava a direcao como "apontando PARA a luz"
        e o ShadowMap como "apontando DA luz". Por isso a camera de
        sombra ficava do lado errado e as faces iluminadas saiam pretas.
    */
    class DirectionalLight
    {
    public:
        DirectionalLight();

        ~DirectionalLight();

        void SetDirection(
            const Vector3& direction
        );

        const Vector3& GetDirection() const;

        void SetColor(
            const Vector3& color
        );

        const Vector3& GetColor() const;

        void SetIntensity(
            float intensity
        );

        float GetIntensity() const;

    private:
        Vector3 direction;

        Vector3 color;

        float intensity;
    };
}