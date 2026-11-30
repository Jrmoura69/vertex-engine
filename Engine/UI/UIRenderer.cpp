#include "UIRenderer.h"

#include "../RHI/RHI.h"

#include <cstddef>
#include <iostream>

namespace Vertex
{
    UIRenderer::UIRenderer()
        : initialized(false)
    {
    }

    UIRenderer::~UIRenderer()
    {
        Shutdown();
    }

    bool UIRenderer::Initialize()
    {
        if (initialized)
        {
            return true;
        }

        if (!RHI::IsReady())
        {
            return false;
        }

        // Shaders/ui.*
        if (!shader.LoadFromFiles("Shaders/ui.vert", "Shaders/ui.frag"))
        {
            std::cerr << "UIRenderer: falha ao criar o shader 2D.\n";
            return false;
        }

        // Retangulos usam uma textura branca 1x1 (assim texto e
        // retangulo compartilham o mesmo shader).
        if (!whiteTexture.CreateSolidColor(255, 255, 255, 255))
        {
            return false;
        }

        RHI::Device& device = RHI::Get();
        vbo = device.CreateBuffer(RHI::BufferType::Vertex, 0, nullptr, RHI::BufferUsage::Dynamic);

        const int stride = static_cast<int>(sizeof(Vertex2D));
        const RHI::VertexAttribute attributes[] = {
            { 0, 2, RHI::AttributeType::Float, false, stride, offsetof(Vertex2D, x) },
            { 1, 2, RHI::AttributeType::Float, false, stride, offsetof(Vertex2D, u) },
            { 2, 4, RHI::AttributeType::Float, false, stride, offsetof(Vertex2D, r) },
        };
        RHI::VertexInputDesc input;
        input.vertexBuffer = vbo;
        input.attributes = attributes;
        input.attributeCount = 3;
        vao = device.CreateVertexInput(input);

        initialized = true;

        return true;
    }

    void UIRenderer::Shutdown()
    {
        if (RHI::IsReady())
        {
            RHI::Get().DestroyBuffer(vbo);
            RHI::Get().DestroyVertexInput(vao);
        }

        vao = {};
        vbo = {};

        shader.Destroy();
        whiteTexture.Destroy();

        vertices.clear();
        batches.clear();

        initialized = false;
    }

    void UIRenderer::AddQuad(
        RHI::TextureHandle texture,
        float x0, float y0, float x1, float y1,
        float u0, float v0, float u1, float v1,
        const Color& color
    )
    {
        if (batches.empty() || batches.back().texture != texture)
        {
            batches.push_back({ texture, vertices.size(), 0 });
        }

        const Vertex2D topLeft     = { x0, y0, u0, v0, color.r, color.g, color.b, color.a };
        const Vertex2D topRight    = { x1, y0, u1, v0, color.r, color.g, color.b, color.a };
        const Vertex2D bottomRight = { x1, y1, u1, v1, color.r, color.g, color.b, color.a };
        const Vertex2D bottomLeft  = { x0, y1, u0, v1, color.r, color.g, color.b, color.a };

        // Dois triangulos.
        vertices.push_back(topLeft);
        vertices.push_back(bottomLeft);
        vertices.push_back(bottomRight);

        vertices.push_back(topLeft);
        vertices.push_back(bottomRight);
        vertices.push_back(topRight);

        batches.back().vertexCount += 6;
    }

    void UIRenderer::Rect(float x, float y, float width, float height, const Color& color)
    {
        if (!initialized)
        {
            return;
        }

        AddQuad(whiteTexture.GetHandle(), x, y, x + width, y + height, 0.0f, 0.0f, 1.0f, 1.0f, color);
    }

    void UIRenderer::Image(const Texture& texture, float x, float y, float width, float height, const Color& color)
    {
        if (!initialized || !texture.IsValid())
        {
            return;
        }

        // As texturas da engine guardam a linha de baixo primeiro: v vai de 1 (topo) a 0.
        AddQuad(texture.GetHandle(), x, y, x + width, y + height, 0.0f, 1.0f, 1.0f, 0.0f, color);
    }

    void UIRenderer::Text(
        const Font& font,
        const std::string& text,
        float x,
        float y,
        const Color& color,
        float scale
    )
    {
        if (!initialized || !font.IsValid())
        {
            return;
        }

        const RHI::TextureHandle texture = font.GetTexture().GetHandle();

        float penX = x;
        float baseline = y + font.GetAscent() * scale;

        for (size_t i = 0; i < text.size();)
        {
            const unsigned int codepoint = Font::NextCodepoint(text, i);

            if (codepoint == '\n')
            {
                penX = x;
                baseline += font.GetLineHeight() * scale;
                continue;
            }

            const Font::Glyph& glyph = font.GetGlyph(codepoint);

            // Espaco e similares nao tem desenho, so avancam a caneta.
            if (glyph.x1 > glyph.x0 && glyph.y1 > glyph.y0)
            {
                AddQuad(
                    texture,
                    penX + glyph.x0 * scale, baseline + glyph.y0 * scale,
                    penX + glyph.x1 * scale, baseline + glyph.y1 * scale,
                    glyph.u0, glyph.v0, glyph.u1, glyph.v1,
                    color
                );
            }

            penX += glyph.advance * scale;
        }
    }

    void UIRenderer::TextCentered(
        const Font& font,
        const std::string& text,
        float centerX,
        float y,
        const Color& color,
        float scale
    )
    {
        // Centraliza cada linha separadamente.
        float lineY = y;
        size_t start = 0;

        while (start <= text.size())
        {
            size_t end = text.find('\n', start);

            if (end == std::string::npos)
            {
                end = text.size();
            }

            const std::string line = text.substr(start, end - start);

            Text(font, line, centerX - font.MeasureWidth(line, scale) * 0.5f, lineY, color, scale);

            lineY += font.GetLineHeight() * scale;
            start = end + 1;
        }
    }

    void UIRenderer::TextShadowed(
        const Font& font,
        const std::string& text,
        float x,
        float y,
        const Color& color,
        float scale
    )
    {
        const float offset = font.GetSize() * scale > 30.0f ? 2.0f : 1.0f;

        Text(font, text, x + offset, y + offset, Color(0.0f, 0.0f, 0.0f, 0.75f * color.a), scale);
        Text(font, text, x, y, color, scale);
    }

    void UIRenderer::Flush(int screenWidth, int screenHeight)
    {
        if (!initialized || vertices.empty() || screenWidth <= 0 || screenHeight <= 0)
        {
            vertices.clear();
            batches.clear();
            return;
        }

        // 2D: sem profundidade, sem descartar faces, com transparencia.
        RHI::Device& device = RHI::Get();
        device.SetDepthTest(false);
        device.SetCullMode(RHI::CullMode::None);
        device.SetBlend(RHI::BlendState::Alpha());

        shader.Use();
        shader.SetInt("uTexture", 0);
        shader.SetVector2("uScreenSize", static_cast<float>(screenWidth), static_cast<float>(screenHeight));

        device.BindVertexInput(vao);
        device.ReallocateBuffer(vbo, vertices.size() * sizeof(Vertex2D), vertices.data(), RHI::BufferUsage::Dynamic);

        for (const Batch& batch : batches)
        {
            device.BindTexture(0, batch.texture);
            device.Draw(RHI::Primitive::Triangles, static_cast<int>(batch.firstVertex), static_cast<int>(batch.vertexCount));
        }

        device.UnbindTexture(0);
        device.BindVertexInput({});

        // Devolve o estado esperado pelo renderer 3D.
        device.SetBlend(RHI::BlendState::Off());
        device.SetCullMode(RHI::CullMode::Back);
        device.SetDepthTest(true);

        vertices.clear();
        batches.clear();
    }
}
