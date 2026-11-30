#include "Input.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace Vertex
{
    Input::Input()
        : keysDown{},
          keysPressed{},
          keysReleased{},
          mouseDown{},
          mousePressed{},
          mouseX(0.0f),
          mouseY(0.0f),
          mouseDeltaX(0.0f),
          mouseDeltaY(0.0f),
          mouseWheel(0.0f),
          gamepad(nullptr),
          gamepadId(0),
          padDown{},
          padPressed{},
          padReleased{},
          padAxes{},
          padDeadZone(0.15f)
    {
    }

    Input::~Input()
    {
        // Se o SDL ja foi encerrado, ele mesmo fechou o controle.
        if (SDL_WasInit(SDL_INIT_GAMEPAD))
        {
            CloseGamepad();
        }
    }

    void Input::Shutdown()
    {
        CloseGamepad();
    }

    void Input::OpenGamepad(SDL_JoystickID id)
    {
        if (gamepad)
        {
            return; // ja estamos usando um controle
        }

        gamepad = SDL_OpenGamepad(id);

        if (!gamepad)
        {
            std::cerr << "Input: nao foi possivel abrir o controle: " << SDL_GetError() << "\n";
            return;
        }

        gamepadId = id;

        std::cout << "Controle conectado: " << GetGamepadName() << "\n";
    }

    void Input::CloseGamepad()
    {
        if (gamepad)
        {
            SDL_CloseGamepad(gamepad);
            gamepad = nullptr;
        }

        gamepadId = 0;

        padDown.fill(false);
        padAxes.fill(0.0f);
    }

    void Input::BeginFrame()
    {
        keysPressed.fill(false);
        keysReleased.fill(false);
        mousePressed.fill(false);
        padPressed.fill(false);
        padReleased.fill(false);

        mouseDeltaX = 0.0f;
        mouseDeltaY = 0.0f;
        mouseWheel = 0.0f;
    }

    void Input::ReleaseAll()
    {
        for (size_t i = 0; i < keysDown.size(); ++i)
        {
            keysReleased[i] = keysReleased[i] || keysDown[i];
        }

        keysDown.fill(false);
        mouseDown.fill(false);
        padDown.fill(false);
        padAxes.fill(0.0f);
    }

    void Input::ProcessEvent(const SDL_Event& event)
    {
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
        {
            const int key = static_cast<int>(event.key.scancode);

            if (key >= 0 && key < SDL_SCANCODE_COUNT)
            {
                // event.key.repeat = tecla segurada gerando repeticao.
                if (!event.key.repeat)
                {
                    keysPressed[static_cast<size_t>(key)] = true;
                }

                keysDown[static_cast<size_t>(key)] = true;
            }
            break;
        }

        case SDL_EVENT_KEY_UP:
        {
            const int key = static_cast<int>(event.key.scancode);

            if (key >= 0 && key < SDL_SCANCODE_COUNT)
            {
                keysDown[static_cast<size_t>(key)] = false;
                keysReleased[static_cast<size_t>(key)] = true;
            }
            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event.button.button < MaxMouseButtons)
            {
                mouseDown[event.button.button] = true;
                mousePressed[event.button.button] = true;
            }
            break;

        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button < MaxMouseButtons)
            {
                mouseDown[event.button.button] = false;
            }
            break;

        case SDL_EVENT_MOUSE_MOTION:
            mouseX = event.motion.x;
            mouseY = event.motion.y;
            mouseDeltaX += event.motion.xrel;
            mouseDeltaY += event.motion.yrel;
            break;

        case SDL_EVENT_MOUSE_WHEEL:
            mouseWheel += event.wheel.y;
            break;

        case SDL_EVENT_GAMEPAD_ADDED:
            OpenGamepad(event.gdevice.which);
            break;

        case SDL_EVENT_GAMEPAD_REMOVED:
            if (gamepad && event.gdevice.which == gamepadId)
            {
                std::cout << "Controle desconectado.\n";
                CloseGamepad();

                // Se houver outro controle ligado, passa a usa-lo.
                int count = 0;
                SDL_JoystickID* ids = SDL_GetGamepads(&count);

                if (ids)
                {
                    for (int i = 0; i < count && !gamepad; ++i)
                    {
                        if (ids[i] != event.gdevice.which)
                        {
                            OpenGamepad(ids[i]);
                        }
                    }

                    SDL_free(ids);
                }
            }
            break;

        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (gamepad && event.gbutton.which == gamepadId &&
                event.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
            {
                padDown[event.gbutton.button] = true;
                padPressed[event.gbutton.button] = true;
            }
            break;

        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (gamepad && event.gbutton.which == gamepadId &&
                event.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
            {
                padDown[event.gbutton.button] = false;
                padReleased[event.gbutton.button] = true;
            }
            break;

        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (gamepad && event.gaxis.which == gamepadId &&
                event.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT)
            {
                // O SDL manda de -32768 a 32767.
                padAxes[event.gaxis.axis] =
                    std::clamp(static_cast<float>(event.gaxis.value) / 32767.0f, -1.0f, 1.0f);
            }
            break;

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            // Sem isso, uma tecla segurada ao trocar de janela
            // fica "presa" ate voltar e solta-la.
            keysDown.fill(false);
            mouseDown.fill(false);
            break;

        default:
            break;
        }
    }

    bool Input::IsKeyDown(SDL_Scancode key) const
    {
        return key >= 0 && key < SDL_SCANCODE_COUNT && keysDown[static_cast<size_t>(key)];
    }

    bool Input::WasKeyPressed(SDL_Scancode key) const
    {
        return key >= 0 && key < SDL_SCANCODE_COUNT && keysPressed[static_cast<size_t>(key)];
    }

    bool Input::WasKeyReleased(SDL_Scancode key) const
    {
        return key >= 0 && key < SDL_SCANCODE_COUNT && keysReleased[static_cast<size_t>(key)];
    }

    bool Input::IsMouseButtonDown(int button) const
    {
        return button >= 0 && button < MaxMouseButtons && mouseDown[static_cast<size_t>(button)];
    }

    bool Input::WasMouseButtonPressed(int button) const
    {
        return button >= 0 && button < MaxMouseButtons && mousePressed[static_cast<size_t>(button)];
    }

    float Input::GetMouseX() const
    {
        return mouseX;
    }

    float Input::GetMouseY() const
    {
        return mouseY;
    }

    float Input::GetMouseDeltaX() const
    {
        return mouseDeltaX;
    }

    float Input::GetMouseDeltaY() const
    {
        return mouseDeltaY;
    }

    float Input::GetMouseWheel() const
    {
        return mouseWheel;
    }

    bool Input::IsGamepadConnected() const
    {
        return gamepad != nullptr;
    }

    const char* Input::GetGamepadName() const
    {
        const char* name = gamepad ? SDL_GetGamepadName(gamepad) : nullptr;

        return name ? name : "";
    }

    bool Input::IsGamepadButtonDown(SDL_GamepadButton button) const
    {
        return button >= 0 && button < SDL_GAMEPAD_BUTTON_COUNT && padDown[static_cast<size_t>(button)];
    }

    bool Input::WasGamepadButtonPressed(SDL_GamepadButton button) const
    {
        return button >= 0 && button < SDL_GAMEPAD_BUTTON_COUNT && padPressed[static_cast<size_t>(button)];
    }

    bool Input::WasGamepadButtonReleased(SDL_GamepadButton button) const
    {
        return button >= 0 && button < SDL_GAMEPAD_BUTTON_COUNT && padReleased[static_cast<size_t>(button)];
    }

    float Input::AxisValue(SDL_GamepadAxis axis) const
    {
        const float value = padAxes[static_cast<size_t>(axis)];
        const float magnitude = std::fabs(value);

        if (magnitude <= padDeadZone)
        {
            return 0.0f;
        }

        // Reescala para o movimento comecar suave logo apos a zona morta.
        const float scaled = (magnitude - padDeadZone) / (1.0f - padDeadZone);

        return value < 0.0f ? -scaled : scaled;
    }

    float Input::GetGamepadLeftX() const
    {
        return AxisValue(SDL_GAMEPAD_AXIS_LEFTX);
    }

    float Input::GetGamepadLeftY() const
    {
        return -AxisValue(SDL_GAMEPAD_AXIS_LEFTY); // SDL: para baixo e positivo
    }

    float Input::GetGamepadRightX() const
    {
        return AxisValue(SDL_GAMEPAD_AXIS_RIGHTX);
    }

    float Input::GetGamepadRightY() const
    {
        return -AxisValue(SDL_GAMEPAD_AXIS_RIGHTY);
    }

    float Input::GetGamepadLeftTrigger() const
    {
        return std::max(AxisValue(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 0.0f);
    }

    float Input::GetGamepadRightTrigger() const
    {
        return std::max(AxisValue(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), 0.0f);
    }

    void Input::RumbleGamepad(float lowFrequency, float highFrequency, int milliseconds)
    {
        if (!gamepad || milliseconds <= 0)
        {
            return;
        }

        const auto toStrength = [](float value)
        {
            return static_cast<Uint16>(std::clamp(value, 0.0f, 1.0f) * 65535.0f);
        };

        // Controles sem vibracao simplesmente ignoram.
        SDL_RumbleGamepad(gamepad, toStrength(lowFrequency), toStrength(highFrequency),
                          static_cast<Uint32>(milliseconds));
    }

    void Input::SetGamepadDeadZone(float deadZone)
    {
        padDeadZone = std::clamp(deadZone, 0.0f, 0.9f);
    }
}
