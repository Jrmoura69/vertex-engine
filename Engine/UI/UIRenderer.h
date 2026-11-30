#pragma once

#include "Font.h"
#include "../Rendering/Shader.h"
#include "../Rendering/Texture.h"

#include <string>
#include <vector>

namespace Vertex
{
    // Cor com transparencia. Cada valor vai de 0 a 1.
    struct Color
    {
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;

        Color() = default;

        Color(float red, float green, float blue, float alpha = 1.0f)
            : r(red), g(green), b(blue), a(alpha)
        {
        }
    };

    /*
        Desenho 2D por cima do jogo: textos e retangulos (placar, vida,
        menus, mensagens).

        Coordenadas em PIXELS, com (0, 0) no canto de CIMA-esquerda.

        E "modo imediato": chame Text()/Rect() TODO frame para o que
        deve aparecer. Pode chamar de qualquer lugar (inclusive dentro
        de SetUpdateCallback); o Engine desenha tudo no fim do frame,
        na ordem em que foi pedido.

            ui.Rect(10, 10, 200, 40, Color(0, 0, 0, 0.5f));
            ui.Text(*fonte, "Pontos: 10", 20, 18);
    */
    class UIRenderer
    {
    public:
        UIRenderer();
        ~UIRenderer();

        UIRenderer(const UIRenderer&) = delete;
        UIRenderer& operator=(const UIRenderer&) = delete;

        bool Initialize();
        void Shutdown();

        // Retangulo preenchido.
        void Rect(float x, float y, float width, float height, const Color& color);

        // Imagem (Texture) num retangulo. color multiplica (alpha = transparencia).
        void Image(const Texture& texture, float x, float y, float width, float height, const Color& color = Color());

        // Texto. (x, y) = canto de cima-esquerda da primeira linha.
        // '\n' quebra a linha.
        void Text(
            const Font& font,
            const std::string& text,
            float x,
            float y,
            const Color& color = Color(),
            float scale = 1.0f
        );

        // Igual a Text(), mas centralizado horizontalmente em 'centerX'.
        void TextCentered(
            const Font& font,
            const std::string& text,
            float centerX,
            float y,
            const Color& color = Color(),
            float scale = 1.0f
        );

        // Texto com sombra escura atras (legivel sobre qualquer fundo).
        void TextShadowed(
            const Font& font,
            const std::string& text,
            float x,
            float y,
            const Color& color = Color(),
            float scale = 1.0f
        );

        // Desenha tudo que foi pedido e limpa a lista. Chamado pelo Engine.
        void Flush(int screenWidth, int screenHeight);

    private:
        struct Vertex2D
        {
            float x, y;
            float u, v;
            float r, g, b, a;
        };

        // Sequencia de vertices que usam a mesma textura.
        struct Batch
        {
            RHI::TextureHandle texture;
            size_t firstVertex;
            size_t vertexCount;
        };

        void AddQuad(
            RHI::TextureHandle texture,
            float x0, float y0, float x1, float y1,
            float u0, float v0, float u1, float v1,
            const Color& color
        );

        std::vector<Vertex2D> vertices;
        std::vector<Batch> batches;

        Shader shader;
        Texture whiteTexture;

        RHI::VertexInputHandle vao;
        RHI::BufferHandle vbo;

        bool initialized;
    };
}
