#include "FreeCameraController.h"

#include "../Input/Input.h"
#include "../Renderer/Camera.h"

#include <algorithm>

namespace Vertex
{
    FreeCameraController::FreeCameraController()
        : moveSpeed(5.0f),
          mouseSensitivity(0.0025f),
          looking(false)
    {
    }

    void FreeCameraController::Update(
        Camera& camera,
        const Input& input,
        SDL_Window* window,
        float deltaTime
    )
    {
        // ---- Olhar com o mouse (botao direito) ----
        const bool wantLook = input.IsMouseButtonDown(SDL_BUTTON_RIGHT);

        if (wantLook != looking && window)
        {
            // Modo relativo: esconde o cursor e o mouse nao "bate" na
            // borda da tela enquanto giramos a camera.
            SDL_SetWindowRelativeMouseMode(window, wantLook);
            looking = wantLook;
        }

        if (looking)
        {
            Vector3 rotation = camera.GetRotation();
            rotation.y += input.GetMouseDeltaX() * mouseSensitivity;
            rotation.x -= input.GetMouseDeltaY() * mouseSensitivity;
            camera.SetRotation(rotation); // SetRotation limita o pitch
        }

        // Analogico direito do controle tambem gira a camera.
        const float stickX = input.GetGamepadRightX();
        const float stickY = input.GetGamepadRightY();

        if (stickX != 0.0f || stickY != 0.0f)
        {
            const float stickSpeed = 2.2f; // radianos por segundo

            Vector3 rotation = camera.GetRotation();
            rotation.y += stickX * stickSpeed * deltaTime;
            rotation.x += stickY * stickSpeed * deltaTime;
            camera.SetRotation(rotation);
        }

        // ---- Velocidade ----
        if (input.GetMouseWheel() != 0.0f)
        {
            moveSpeed *= input.GetMouseWheel() > 0.0f ? 1.2f : 1.0f / 1.2f;
            moveSpeed = std::clamp(moveSpeed, 0.5f, 200.0f);
        }

        float speed = moveSpeed;

        if (input.IsKeyDown(SDL_SCANCODE_LSHIFT) || input.IsKeyDown(SDL_SCANCODE_RSHIFT))
        {
            speed *= 3.0f;
        }

        speed *= 1.0f + input.GetGamepadRightTrigger() * 2.0f;

        // ---- Movimento ----
        Vector3 move(0.0f, 0.0f, 0.0f);

        if (input.IsKeyDown(SDL_SCANCODE_W)) move += camera.GetForward();
        if (input.IsKeyDown(SDL_SCANCODE_S)) move -= camera.GetForward();
        if (input.IsKeyDown(SDL_SCANCODE_D)) move += camera.GetRight();
        if (input.IsKeyDown(SDL_SCANCODE_A)) move -= camera.GetRight();

        if (input.IsKeyDown(SDL_SCANCODE_E) || input.IsKeyDown(SDL_SCANCODE_SPACE))
        {
            move += Vector3::Up();
        }

        if (input.IsKeyDown(SDL_SCANCODE_Q) || input.IsKeyDown(SDL_SCANCODE_LCTRL))
        {
            move -= Vector3::Up();
        }

        if (move.LengthSquared() > 0.0f)
        {
            move = move.Normalized();
        }

        // Controle: o analogico e "proporcional" (empurrar pouco = andar devagar),
        // por isso entra depois de normalizar o teclado.
        move += camera.GetForward() * input.GetGamepadLeftY();
        move += camera.GetRight() * input.GetGamepadLeftX();

        if (input.IsGamepadButtonDown(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) move += Vector3::Up();
        if (input.IsGamepadButtonDown(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER))  move -= Vector3::Up();

        if (move.LengthSquared() > 1.0f)
        {
            move = move.Normalized();
        }

        if (move.LengthSquared() > 0.0f)
        {
            camera.SetPosition(camera.GetPosition() + move * speed * deltaTime);
        }
    }

    void FreeCameraController::SetMoveSpeed(float unitsPerSecond)
    {
        moveSpeed = std::max(unitsPerSecond, 0.01f);
    }

    float FreeCameraController::GetMoveSpeed() const
    {
        return moveSpeed;
    }

    void FreeCameraController::SetMouseSensitivity(float radiansPerPixel)
    {
        mouseSensitivity = radiansPerPixel;
    }
}
