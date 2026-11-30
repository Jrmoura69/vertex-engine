#pragma once

#include "UIRenderer.h"

#include <string>
#include <vector>

namespace Vertex
{
    class Input;

    /*
        Botoes, caixas de marcar, sliders e listas de escolha para o
        JOGADOR (menus, pausa, opcoes). Funcionam com mouse, teclado
        (setas/WASD + Enter/Espaco) e controle (direcional ou analogico
        + botao A; B/Esc = voltar).

        Modo imediato, como o resto do UIRenderer: chame todo frame.

            widgets.BeginFrame(&input, mouseX, mouseY);
            if (widgets.Button("Jogar", 540, 300, 200, 50)) { ... }
            widgets.Slider("Musica", volume, 0, 1, 540, 360, 300, 40);

        O foco (qual item esta "aceso" para o teclado/controle) segue a
        ordem em que os itens sao chamados.
    */
    class UIWidgets
    {
    public:
        struct Style
        {
            Color panel = Color(0.08f, 0.09f, 0.13f, 0.88f);
            Color normal = Color(0.14f, 0.16f, 0.23f, 0.92f);
            Color hover = Color(0.25f, 0.4f, 0.75f, 0.95f);
            Color focus = Color(0.32f, 0.52f, 0.92f, 0.98f);
            Color accent = Color(1.0f, 0.78f, 0.3f, 1.0f);
            Color text = Color(1.0f, 1.0f, 1.0f, 1.0f);
            Color muted = Color(0.7f, 0.74f, 0.82f, 1.0f);
        };

        void SetTargets(UIRenderer* renderer, const Font* font);

        // Uma vez por frame, antes dos itens. mouseX/Y em pixels.
        void BeginFrame(const Input* input, float mouseX, float mouseY);

        bool Button(const std::string& text, float x, float y, float width, float height, float textSize = 24.0f);

        // Devolvem true no frame em que o valor mudou.
        bool Toggle(const std::string& text, bool& value, float x, float y, float width, float height, float textSize = 24.0f);
        bool Slider(const std::string& text, float& value, float minimum, float maximum,
                    float x, float y, float width, float height, float textSize = 24.0f);
        bool Select(const std::string& text, int& index, const std::vector<std::string>& options,
                    float x, float y, float width, float height, float textSize = 24.0f);

        // Fundo de painel (janela de menu).
        void Panel(float x, float y, float width, float height);

        // B (controle) ou Esc foi apertado neste frame.
        bool BackPressed() const;

        // Volta o foco para o primeiro item (ao abrir um menu).
        void FocusFirst();

        int GetFocusIndex() const;
        int GetItemCount() const;
        bool IsNavigating() const;   // usando teclado/controle (o foco aparece)

        Style style;

    private:
        // Registra o item; devolve o estado dele neste frame.
        struct ItemState
        {
            bool hovered = false;
            bool focused = false;
            bool activated = false;   // clique, Enter ou A
            int step = 0;             // -1 / +1: esquerda / direita
        };

        ItemState Register(float x, float y, float width, float height);
        void DrawLabel(const std::string& text, float x, float y, float height, float textSize, const Color& color, bool centered, float width);

        UIRenderer* renderer = nullptr;
        const Font* font = nullptr;
        const Input* input = nullptr;

        float mouseX = 0.0f;
        float mouseY = 0.0f;
        float lastMouseX = -1.0f;
        float lastMouseY = -1.0f;

        int focus = 0;
        int itemCount = 0;       // itens chamados neste frame
        int lastItemCount = 0;   // do frame passado (para navegar)
        bool navigating = false;

        bool activatePressed = false;
        bool clicked = false;
        bool mouseDown = false;
        int horizontal = 0;
        bool back = false;

        int dragging = -1;       // slider sendo arrastado com o mouse

        float stickLatchY = 0.0f;
        float stickLatchX = 0.0f;
    };
}
