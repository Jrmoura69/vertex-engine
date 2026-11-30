#include "UIWidgets.h"

#include "../Input/Input.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    void UIWidgets::SetTargets(UIRenderer* newRenderer, const Font* newFont)
    {
        renderer = newRenderer;
        font = newFont;
    }

    void UIWidgets::BeginFrame(const Input* newInput, float newMouseX, float newMouseY)
    {
        input = newInput;
        mouseX = newMouseX;
        mouseY = newMouseY;

        lastItemCount = itemCount;
        itemCount = 0;

        activatePressed = false;
        clicked = false;
        mouseDown = false;
        horizontal = 0;
        back = false;

        if (!input)
        {
            return;
        }

        int vertical = 0;

        auto key = [this](SDL_Scancode code) { return input->WasKeyPressed(code); };
        auto pad = [this](SDL_GamepadButton button) { return input->WasGamepadButtonPressed(button); };

        if (key(SDL_SCANCODE_DOWN) || key(SDL_SCANCODE_S) || pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN)) vertical = 1;
        if (key(SDL_SCANCODE_UP) || key(SDL_SCANCODE_W) || pad(SDL_GAMEPAD_BUTTON_DPAD_UP)) vertical = -1;
        if (key(SDL_SCANCODE_RIGHT) || key(SDL_SCANCODE_D) || pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) horizontal = 1;
        if (key(SDL_SCANCODE_LEFT) || key(SDL_SCANCODE_A) || pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT)) horizontal = -1;

        // Analogico: conta so quando passa da metade (e precisa voltar ao centro).
        const float stickY = input->GetGamepadLeftY();
        const float stickX = input->GetGamepadLeftX();

        if (std::fabs(stickY) > 0.6f && std::fabs(stickLatchY) < 0.3f) vertical = stickY > 0.0f ? 1 : -1;
        if (std::fabs(stickX) > 0.6f && std::fabs(stickLatchX) < 0.3f) horizontal = stickX > 0.0f ? 1 : -1;
        stickLatchY = std::fabs(stickY) > 0.6f ? stickY : (std::fabs(stickY) < 0.3f ? 0.0f : stickLatchY);
        stickLatchX = std::fabs(stickX) > 0.6f ? stickX : (std::fabs(stickX) < 0.3f ? 0.0f : stickLatchX);

        activatePressed = key(SDL_SCANCODE_RETURN) || key(SDL_SCANCODE_KP_ENTER) || key(SDL_SCANCODE_SPACE) ||
                          pad(SDL_GAMEPAD_BUTTON_SOUTH);
        back = key(SDL_SCANCODE_ESCAPE) || pad(SDL_GAMEPAD_BUTTON_EAST);

        clicked = input->WasMouseButtonPressed(1);
        mouseDown = input->IsMouseButtonDown(1);

        if (!mouseDown)
        {
            dragging = -1;
        }

        if (vertical != 0 || horizontal != 0 || activatePressed)
        {
            navigating = true;
        }

        // Mexeu o mouse: o foco volta a seguir o mouse.
        if (std::fabs(mouseX - lastMouseX) > 2.0f || std::fabs(mouseY - lastMouseY) > 2.0f || clicked)
        {
            if (lastMouseX >= 0.0f)
            {
                navigating = false;
            }

            lastMouseX = mouseX;
            lastMouseY = mouseY;
        }

        if (lastItemCount > 0)
        {
            focus = std::clamp(focus, 0, lastItemCount - 1);

            if (vertical != 0)
            {
                focus = (focus + vertical + lastItemCount) % lastItemCount;
            }
        }
        else
        {
            focus = 0;
        }
    }

    void UIWidgets::FocusFirst()
    {
        focus = 0;
    }

    int UIWidgets::GetFocusIndex() const
    {
        return focus;
    }

    int UIWidgets::GetItemCount() const
    {
        return lastItemCount;
    }

    bool UIWidgets::IsNavigating() const
    {
        return navigating;
    }

    bool UIWidgets::BackPressed() const
    {
        return back;
    }

    UIWidgets::ItemState UIWidgets::Register(float x, float y, float width, float height)
    {
        ItemState state;
        const int index = itemCount++;

        state.hovered = mouseX >= x && mouseY >= y && mouseX <= x + width && mouseY <= y + height;

        if (state.hovered && !navigating)
        {
            focus = index;
        }

        state.focused = focus == index && (navigating || state.hovered);

        if (state.focused && navigating)
        {
            state.activated = activatePressed;
            state.step = horizontal;
        }

        if (state.hovered && clicked)
        {
            state.activated = true;
            focus = index;
        }

        return state;
    }

    void UIWidgets::DrawLabel(const std::string& text, float x, float y, float height, float textSize,
                              const Color& color, bool centered, float width)
    {
        if (!renderer || !font || !font->IsValid())
        {
            return;
        }

        const float scale = textSize / font->GetSize();
        const float textY = y + (height - font->GetLineHeight() * scale) * 0.5f;

        if (centered)
        {
            renderer->TextCentered(*font, text, x + width * 0.5f, textY, color, scale);
        }
        else
        {
            renderer->Text(*font, text, x, textY, color, scale);
        }
    }

    void UIWidgets::Panel(float x, float y, float width, float height)
    {
        if (renderer)
        {
            renderer->Rect(x, y, width, height, style.panel);
            renderer->Rect(x, y, width, 3.0f, style.accent);
        }
    }

    bool UIWidgets::Button(const std::string& text, float x, float y, float width, float height, float textSize)
    {
        const ItemState state = Register(x, y, width, height);

        if (renderer)
        {
            renderer->Rect(x, y, width, height, state.focused ? style.focus : (state.hovered ? style.hover : style.normal));

            if (state.focused)
            {
                renderer->Rect(x, y + height - 3.0f, width, 3.0f, style.accent);
            }
        }

        DrawLabel(text, x, y, height, textSize, style.text, true, width);

        return state.activated;
    }

    bool UIWidgets::Toggle(const std::string& text, bool& value, float x, float y, float width, float height, float textSize)
    {
        const ItemState state = Register(x, y, width, height);
        const bool changed = state.activated || state.step != 0;

        if (changed)
        {
            value = state.step != 0 ? state.step > 0 : !value;
        }

        if (renderer)
        {
            renderer->Rect(x, y, width, height, state.focused ? style.focus : (state.hovered ? style.hover : style.normal));

            const float box = height * 0.55f;
            const float boxX = x + width - box - height * 0.3f;
            const float boxY = y + (height - box) * 0.5f;
            renderer->Rect(boxX, boxY, box, box, Color(0.05f, 0.05f, 0.08f, 1.0f));

            if (value)
            {
                renderer->Rect(boxX + box * 0.2f, boxY + box * 0.2f, box * 0.6f, box * 0.6f, style.accent);
            }
        }

        DrawLabel(text, x + height * 0.3f, y, height, textSize, style.text, false, width);

        return changed;
    }

    bool UIWidgets::Slider(const std::string& text, float& value, float minimum, float maximum,
                           float x, float y, float width, float height, float textSize)
    {
        const int index = itemCount;
        const ItemState state = Register(x, y, width, height);

        if (maximum < minimum)
        {
            std::swap(minimum, maximum);
        }

        const float range = std::max(maximum - minimum, 1e-6f);
        const float old = value;

        // Barra na metade direita do item.
        const float barX = x + width * 0.45f;
        const float barWidth = width * 0.5f;
        const float barY = y + height * 0.5f - 3.0f;

        if (state.hovered && clicked)
        {
            dragging = index;
        }

        if (dragging == index && mouseDown)
        {
            value = minimum + std::clamp((mouseX - barX) / barWidth, 0.0f, 1.0f) * range;
        }

        if (state.step != 0)
        {
            value += range * 0.05f * static_cast<float>(state.step);
        }

        value = std::clamp(value, minimum, maximum);

        if (renderer)
        {
            renderer->Rect(x, y, width, height, state.focused ? style.focus : (state.hovered ? style.hover : style.normal));
            renderer->Rect(barX, barY, barWidth, 6.0f, Color(0.05f, 0.05f, 0.08f, 1.0f));

            const float t = (value - minimum) / range;
            renderer->Rect(barX, barY, barWidth * t, 6.0f, style.accent);
            renderer->Rect(barX + barWidth * t - 5.0f, y + height * 0.2f, 10.0f, height * 0.6f, style.text);
        }

        DrawLabel(text, x + height * 0.3f, y, height, textSize, style.text, false, width);

        return value != old;
    }

    bool UIWidgets::Select(const std::string& text, int& index, const std::vector<std::string>& options,
                           float x, float y, float width, float height, float textSize)
    {
        const ItemState state = Register(x, y, width, height);
        const int count = static_cast<int>(options.size());
        const int old = index;

        if (count > 0)
        {
            int step = state.step;

            // Clique: no lado esquerdo do valor volta, no direito avanca.
            if (state.activated && step == 0)
            {
                step = (!navigating && mouseX < x + width * 0.7f && mouseX >= x + width * 0.45f) ? -1 : 1;
            }

            index = ((std::clamp(index, 0, count - 1) + step) % count + count) % count;
        }

        if (renderer)
        {
            renderer->Rect(x, y, width, height, state.focused ? style.focus : (state.hovered ? style.hover : style.normal));
        }

        DrawLabel(text, x + height * 0.3f, y, height, textSize, style.text, false, width);

        if (count > 0)
        {
            const std::string shown = "<  " + options[static_cast<size_t>(index)] + "  >";
            DrawLabel(shown, x + width * 0.45f, y, height, textSize, style.accent, true, width * 0.5f);
        }

        return index != old;
    }
}
