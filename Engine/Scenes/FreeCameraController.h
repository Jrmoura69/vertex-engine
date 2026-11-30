#pragma once

#include <SDL3/SDL.h>

namespace Vertex
{
    class Camera;
    class Input;

    /*
        Camera livre estilo editor:
          - segure o botao DIREITO do mouse e mova para olhar
          - W A S D movem, E / Q (ou Espaco / Ctrl) sobem e descem
          - Shift = mais rapido, rodinha = muda a velocidade
          - controle: analogico esquerdo move, direito olha,
            LB/RB descem/sobem, gatilho direito = mais rapido
    */
    class FreeCameraController
    {
    public:
        FreeCameraController();

        void Update(Camera& camera, const Input& input, SDL_Window* window, float deltaTime);

        void SetMoveSpeed(float unitsPerSecond);
        float GetMoveSpeed() const;

        void SetMouseSensitivity(float radiansPerPixel);

    private:
        float moveSpeed;
        float mouseSensitivity;
        bool looking;
    };
}
