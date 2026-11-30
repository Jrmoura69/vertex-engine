#pragma once

#include <SDL3/SDL.h>

#include <array>

namespace Vertex
{
    /*
        Teclado, mouse e controle (gamepad).

        Teclas usam SDL_Scancode (posicao fisica da tecla), entao WASD
        funciona igual em teclado ABNT2, US, AZERTY...

            if (input.IsKeyDown(SDL_SCANCODE_W))       // segurando
            if (input.WasKeyPressed(SDL_SCANCODE_SPACE)) // so no frame em que apertou

        Controle: funciona com Xbox, PlayStation, Switch Pro e a maioria
        dos genericos; pode ser conectado/desconectado com o jogo aberto.
        E usado o primeiro controle encontrado. Os botoes tem nomes por
        POSICAO: SOUTH = A (Xbox) / X (PlayStation), EAST = B / bolinha,
        WEST = X / quadrado, NORTH = Y / triangulo.

            if (input.WasGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH)) // pular
            float x = input.GetGamepadLeftX();   // -1 (esquerda) a +1 (direita)
            float y = input.GetGamepadLeftY();   // -1 (baixo)    a +1 (CIMA)
    */
    class Input
    {
    public:
        Input();
        ~Input();

        Input(const Input&) = delete;
        Input& operator=(const Input&) = delete;

        // Fecha o controle. Chamado pelo Engine antes de encerrar o SDL.
        void Shutdown();

        // Chamado pelo Engine no inicio de cada frame, antes dos eventos.
        void BeginFrame();

        // Chamado pelo Engine para cada evento do SDL.
        void ProcessEvent(const SDL_Event& event);

        // Solta tudo (teclas, botoes, analogicos). O editor chama quando o
        // painel do jogo perde o foco, para nada ficar "preso".
        void ReleaseAll();

        bool IsKeyDown(SDL_Scancode key) const;
        bool WasKeyPressed(SDL_Scancode key) const;
        bool WasKeyReleased(SDL_Scancode key) const;

        // button: SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE
        bool IsMouseButtonDown(int button) const;
        bool WasMouseButtonPressed(int button) const;

        float GetMouseX() const;
        float GetMouseY() const;

        // Quanto o mouse andou neste frame (em pixels).
        float GetMouseDeltaX() const;
        float GetMouseDeltaY() const;

        // Rodinha neste frame (positivo = para cima).
        float GetMouseWheel() const;

        // ---------------- Controle (gamepad) ----------------
        bool IsGamepadConnected() const;
        const char* GetGamepadName() const; // "" se nao houver

        bool IsGamepadButtonDown(SDL_GamepadButton button) const;
        bool WasGamepadButtonPressed(SDL_GamepadButton button) const;
        bool WasGamepadButtonReleased(SDL_GamepadButton button) const;

        // Analogicos: -1 a +1, ja com "zona morta" (pequenos desvios do
        // centro viram 0). No eixo Y, CIMA e positivo.
        float GetGamepadLeftX() const;
        float GetGamepadLeftY() const;
        float GetGamepadRightX() const;
        float GetGamepadRightY() const;

        // Gatilhos (LT/RT, L2/R2): 0 (solto) a 1 (apertado ate o fim).
        float GetGamepadLeftTrigger() const;
        float GetGamepadRightTrigger() const;

        // Vibracao: forcas de 0 a 1 (motor grave, motor agudo).
        void RumbleGamepad(float lowFrequency, float highFrequency, int milliseconds);

        void SetGamepadDeadZone(float deadZone);

    private:
        void OpenGamepad(SDL_JoystickID id);
        void CloseGamepad();
        float AxisValue(SDL_GamepadAxis axis) const;

        static constexpr int MaxMouseButtons = 8;

        std::array<bool, SDL_SCANCODE_COUNT> keysDown;
        std::array<bool, SDL_SCANCODE_COUNT> keysPressed;
        std::array<bool, SDL_SCANCODE_COUNT> keysReleased;

        std::array<bool, MaxMouseButtons> mouseDown;
        std::array<bool, MaxMouseButtons> mousePressed;

        float mouseX;
        float mouseY;
        float mouseDeltaX;
        float mouseDeltaY;
        float mouseWheel;

        SDL_Gamepad* gamepad;
        SDL_JoystickID gamepadId;

        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> padDown;
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> padPressed;
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> padReleased;

        std::array<float, SDL_GAMEPAD_AXIS_COUNT> padAxes; // valores crus, -1 a 1

        float padDeadZone;
    };
}
