#include "UI/UILayout.h"
#include "UI/Font.h"
#include "UI/UIWidgets.h"
#include <json.hpp>

#include <iostream>

#include "../Core/FileVersion.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Vertex
{
    namespace
    {
        using Json = nlohmann::json;

        const char* const TypeKeys[] = { "panel", "text", "image", "button", "bar" };
        const char* const AnchorKeys[] = { "top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom", "bottom-right" };
        const char* const AlignKeys[] = { "left", "center", "right" };
        const char* const ActionKeys[] = { "none", "load-scene", "open-screen", "close-screen", "quit", "event" };

        template <typename E, size_t N>
        E FromKey(const std::string& key, const char* const (&keys)[N], E fallback)
        {
            for (size_t i = 0; i < N; ++i) if (key == keys[i]) return static_cast<E>(i);
            return fallback;
        }

        Json ColorJson(const Color& c) { return Json::array({ c.r, c.g, c.b, c.a }); }

        Color ReadColor(const Json& j, const Color& fallback)
        {
            if (!j.is_array() || j.size() < 3) return fallback;
            Color c = fallback;
            c.r = j[0].get<float>(); c.g = j[1].get<float>(); c.b = j[2].get<float>();
            c.a = j.size() > 3 ? j[3].get<float>() : 1.0f;
            return c;
        }

        // Ponto da ancora (0, 0.5, 1) em cada eixo.
        void AnchorFactors(UIAnchor anchor, float& fx, float& fy)
        {
            const int index = static_cast<int>(anchor);
            fx = (index % 3) * 0.5f;
            fy = (index / 3) * 0.5f;
        }

        void ShadowText(UIRenderer& renderer, const Font& font, const std::string& text, float x, float y, const Color& color, float scale)
        {
            const float offset = std::max(1.0f, 2.0f * scale * font.GetSize() / 32.0f);
            renderer.Text(font, text, x + offset, y + offset, Color(0.0f, 0.0f, 0.0f, 0.6f * color.a), scale);
            renderer.Text(font, text, x, y, color, scale);
        }

        void DrawAligned(UIRenderer& renderer, const Font& font, const std::string& text, const UIRect& rect, float size, UITextAlign align,
                         const Color& color)
        {
            if (text.empty() || !font.IsValid()) return;
            const float scale = size / font.GetSize();

            // Varias linhas: altura total centralizada no retangulo.
            int lines = 1;
            for (char c : text) if (c == '\n') ++lines;
            const float lineHeight = font.GetLineHeight() * scale;
            float y = rect.y + (rect.height - lineHeight * static_cast<float>(lines)) * 0.5f;

            size_t start = 0;
            while (start <= text.size())
            {
                const size_t end = text.find('\n', start);
                const std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
                const float width = font.MeasureWidth(line, scale);
                float x = rect.x;
                if (align == UITextAlign::Center) x = rect.x + (rect.width - width) * 0.5f;
                else if (align == UITextAlign::Right) x = rect.x + rect.width - width;
                ShadowText(renderer, font, line, x, y, color, scale);
                y += lineHeight;
                if (end == std::string::npos) break;
                start = end + 1;
            }
        }
    }

    float UILayout::Scale(float screenWidth, float screenHeight) const
    {
        if (referenceWidth <= 0.0f || referenceHeight <= 0.0f) return 1.0f;
        return std::max(0.01f, std::min(screenWidth / referenceWidth, screenHeight / referenceHeight));
    }

    UIRect UILayout::Rect(const UIElement& element, float screenWidth, float screenHeight) const
    {
        const float s = Scale(screenWidth, screenHeight);
        float fx = 0.0f, fy = 0.0f;
        AnchorFactors(element.anchor, fx, fy);

        UIRect rect;
        rect.width = element.width * s;
        rect.height = element.height * s;
        rect.x = screenWidth * fx + element.x * s - rect.width * fx;
        rect.y = screenHeight * fy + element.y * s - rect.height * fy;
        return rect;
    }

    void UILayout::PlaceAt(UIElement& element, float rectX, float rectY, float screenWidth, float screenHeight) const
    {
        const float s = Scale(screenWidth, screenHeight);
        float fx = 0.0f, fy = 0.0f;
        AnchorFactors(element.anchor, fx, fy);
        element.x = (rectX - screenWidth * fx + element.width * s * fx) / s;
        element.y = (rectY - screenHeight * fy + element.height * s * fy) / s;
    }

    int UILayout::HitTest(float px, float py, float screenWidth, float screenHeight, bool onlyVisible) const
    {
        for (int i = static_cast<int>(elements.size()) - 1; i >= 0; --i)
        {
            const UIElement& element = elements[static_cast<size_t>(i)];
            if (onlyVisible && !element.visible) continue;
            if (Rect(element, screenWidth, screenHeight).Contains(px, py)) return i;
        }
        return -1;
    }

    int UILayout::Find(const std::string& name) const
    {
        for (size_t i = 0; i < elements.size(); ++i) if (elements[i].name == name) return static_cast<int>(i);
        return -1;
    }

    std::string UILayout::UniqueName(const std::string& base) const
    {
        if (Find(base) < 0) return base;
        for (int n = 2;; ++n)
        {
            const std::string candidate = base + " " + std::to_string(n);
            if (Find(candidate) < 0) return candidate;
        }
    }

    std::string UILayout::SaveToString() const
    {
        Json root;
        FileVersion::Stamp(root, "vertex-ui");
        root["reference"] = Json::array({ referenceWidth, referenceHeight });
        Json list = Json::array();

        for (const UIElement& e : elements)
        {
            Json j;
            j["name"] = e.name;
            j["type"] = TypeKeys[static_cast<int>(e.type)];
            j["anchor"] = AnchorKeys[static_cast<int>(e.anchor)];
            j["position"] = Json::array({ e.x, e.y });
            j["size"] = Json::array({ e.width, e.height });
            if (!e.visible) j["visible"] = false;

            if (e.type == UIElementType::Text || e.type == UIElementType::Button || e.type == UIElementType::Bar)
            {
                j["text"] = e.text;
                j["textSize"] = e.textSize;
                j["align"] = AlignKeys[static_cast<int>(e.align)];
            }

            j["color"] = ColorJson(e.color);
            if (e.type != UIElementType::Text && e.type != UIElementType::Image) j["background"] = ColorJson(e.background);
            if (e.type == UIElementType::Image) j["image"] = e.image;

            if (e.type == UIElementType::Button)
            {
                j["action"] = ActionKeys[static_cast<int>(e.action)];
                if (!e.target.empty()) j["target"] = e.target;
            }

            if (e.type == UIElementType::Bar)
            {
                j["value"] = e.value;
                j["max"] = e.maxValue;
            }

            list.push_back(std::move(j));
        }

        root["elements"] = std::move(list);
        return root.dump(2) + "\n";
    }

    bool UILayout::LoadFromString(const std::string& text, std::string& error)
    {
        Json root = Json::parse(text, nullptr, false);

        if (root.is_discarded() || !root.is_object())
        {
            error = "arquivo de tela quebrado (JSON inválido)";
            return false;
        }

        if (root.value("format", std::string()) != "vertex-ui")
        {
            error = "não é uma tela de UI (format != vertex-ui)";
            return false;
        }

        const FileVersion::Result version = FileVersion::Upgrade("vertex-ui", root);
        if (!version.ok)
        {
            error = version.error;
            return false;
        }
        if (const std::string note = FileVersion::Describe("vertex-ui", version, "(tela)"); !note.empty()) std::cout << note << "\n";

        UILayout loaded;

        try
        {
            if (root.contains("reference") && root["reference"].is_array() && root["reference"].size() >= 2)
            {
                loaded.referenceWidth = std::max(16.0f, root["reference"][0].get<float>());
                loaded.referenceHeight = std::max(16.0f, root["reference"][1].get<float>());
            }

            if (root.contains("elements") && root["elements"].is_array())
            {
                for (const Json& j : root["elements"])
                {
                    if (!j.is_object()) continue;
                    UIElement e;
                    e.name = j.value("name", std::string("Elemento"));
                    e.type = FromKey(j.value("type", std::string("text")), TypeKeys, UIElementType::Text);
                    e.anchor = FromKey(j.value("anchor", std::string("top-left")), AnchorKeys, UIAnchor::TopLeft);
                    if (j.contains("position") && j["position"].is_array() && j["position"].size() >= 2)
                    {
                        e.x = j["position"][0].get<float>();
                        e.y = j["position"][1].get<float>();
                    }
                    if (j.contains("size") && j["size"].is_array() && j["size"].size() >= 2)
                    {
                        e.width = std::max(1.0f, j["size"][0].get<float>());
                        e.height = std::max(1.0f, j["size"][1].get<float>());
                    }
                    e.visible = j.value("visible", true);
                    e.text = j.value("text", std::string());
                    e.textSize = std::clamp(j.value("textSize", 28.0f), 4.0f, 400.0f);
                    e.align = FromKey(j.value("align", std::string("left")), AlignKeys, UITextAlign::Left);
                    if (j.contains("color")) e.color = ReadColor(j["color"], e.color);
                    if (j.contains("background")) e.background = ReadColor(j["background"], e.background);
                    e.image = j.value("image", std::string());
                    e.action = FromKey(j.value("action", std::string("none")), ActionKeys, UIAction::None);
                    e.target = j.value("target", std::string());
                    e.value = j.value("value", std::string());
                    e.maxValue = j.value("max", 100.0f);
                    loaded.elements.push_back(std::move(e));
                }
            }
        }
        catch (const std::exception& exception)
        {
            error = std::string("campo com tipo errado: ") + exception.what();
            return false;
        }

        *this = std::move(loaded);
        return true;
    }

    std::string UIFormat(const std::string& text, const UIBindings& bindings)
    {
        std::string out;
        out.reserve(text.size());
        size_t i = 0;

        while (i < text.size())
        {
            const size_t open = text.find('{', i);

            if (open == std::string::npos)
            {
                out.append(text, i, std::string::npos);
                break;
            }

            const size_t close = text.find('}', open + 1);

            if (close == std::string::npos)
            {
                out.append(text, i, std::string::npos);
                break;
            }

            out.append(text, i, open - i);
            const std::string key = text.substr(open + 1, close - open - 1);
            std::string value;

            if (bindings.text && bindings.text(key, value))
            {
                out += value;
            }
            else
            {
                float number = 0.0f, maximum = 0.0f;

                if (bindings.number && bindings.number(key, number, maximum))
                {
                    char buffer[32];
                    if (std::fabs(number - std::round(number)) < 1e-3f) std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(std::round(number)));
                    else std::snprintf(buffer, sizeof(buffer), "%.1f", number);
                    out += buffer;
                }
                else
                {
                    out += "?";
                }
            }

            i = close + 1;
        }

        return out;
    }

    int DrawUILayout(const UILayout& layout, float screenWidth, float screenHeight, UIDrawContext& context)
    {
        if (!context.renderer)
        {
            return -1;
        }

        UIRenderer& renderer = *context.renderer;
        const float s = layout.Scale(screenWidth, screenHeight);
        int clicked = -1;

        for (size_t i = 0; i < layout.elements.size(); ++i)
        {
            const UIElement& e = layout.elements[i];

            if (!e.visible && !context.editorPreview)
            {
                continue;
            }

            float fade = e.visible ? 1.0f : 0.3f;
            float motionScale = 1.0f;
            UIRect rect = layout.Rect(e, screenWidth, screenHeight);

            if (context.motion)
            {
                const auto moved = context.motion->find(e.name);
                if (moved != context.motion->end())
                {
                    const UIElementMotion& m = moved->second;
                    if (m.alpha <= 0.002f) continue;
                    fade *= std::clamp(m.alpha, 0.0f, 1.0f);
                    const float cx = rect.x + rect.width * 0.5f + m.dx * s;
                    const float cy = rect.y + rect.height * 0.5f + m.dy * s;
                    motionScale = std::max(m.scale, 0.0f);
                    rect.width *= m.scale;
                    rect.height *= m.scale;
                    rect.x = cx - rect.width * 0.5f;
                    rect.y = cy - rect.height * 0.5f;
                }
            }
            Color color = e.color;
            color.a *= fade;
            Color background = e.background;
            background.a *= fade;

            std::string text = e.text;
            if (context.textOverrides)
            {
                for (const auto& item : *context.textOverrides) if (item.first == e.name) text = item.second;
            }
            text = UIFormat(text, context.bindings);

            switch (e.type)
            {
            case UIElementType::Panel:
                renderer.Rect(rect.x, rect.y, rect.width, rect.height, background);
                break;

            case UIElementType::Text:
                if (context.font) DrawAligned(renderer, *context.font, text, rect, e.textSize * s * motionScale, e.align, color);
                break;

            case UIElementType::Image:
            {
                ::Texture* texture = context.loadTexture && !e.image.empty() ? context.loadTexture(e.image) : nullptr;

                if (texture)
                {
                    renderer.Image(*texture, rect.x, rect.y, rect.width, rect.height, color);
                }
                else if (context.editorPreview)
                {
                    renderer.Rect(rect.x, rect.y, rect.width, rect.height, Color(0.3f, 0.34f, 0.4f, 0.6f * fade));
                    if (context.font) DrawAligned(renderer, *context.font, e.image.empty() ? "(imagem)" : "imagem não encontrada", rect,
                                                  std::min(20.0f, rect.height * 0.4f), UITextAlign::Center, Color(1, 1, 1, 0.8f * fade));
                }
                break;
            }

            case UIElementType::Button:
                if (context.widgets && e.visible)
                {
                    UIWidgets::Style saved = context.widgets->style;
                    context.widgets->style.normal = background;
                    context.widgets->style.text = color;
                    if (context.widgets->Button(text, rect.x, rect.y, rect.width, rect.height, e.textSize * s * motionScale)) clicked = static_cast<int>(i);
                    context.widgets->style = saved;
                }
                else
                {
                    renderer.Rect(rect.x, rect.y, rect.width, rect.height, background);
                    if (context.font) DrawAligned(renderer, *context.font, text, rect, e.textSize * s * motionScale, UITextAlign::Center, color);
                }
                break;

            case UIElementType::Bar:
            {
                float value = 0.0f, maximum = e.maxValue;
                bool found = context.bindings.number && !e.value.empty() && context.bindings.number(e.value, value, maximum);
                if (!found) { value = context.editorPreview ? e.maxValue * 0.7f : 0.0f; maximum = e.maxValue; }
                if (maximum <= 0.0f) maximum = e.maxValue > 0.0f ? e.maxValue : 1.0f;
                const float ratio = std::clamp(value / maximum, 0.0f, 1.0f);
                renderer.Rect(rect.x, rect.y, rect.width, rect.height, background);
                const float pad = std::max(1.0f, 3.0f * s);
                renderer.Rect(rect.x + pad, rect.y + pad, std::max(0.0f, (rect.width - pad * 2.0f) * ratio), rect.height - pad * 2.0f, color);
                if (context.font && !text.empty())
                    DrawAligned(renderer, *context.font, text, rect, e.textSize * s * motionScale, UITextAlign::Center, Color(1.0f, 1.0f, 1.0f, fade));
                break;
            }
            }
        }

        return clicked;
    }

    const char* UIElementTypeName(UIElementType type)
    {
        static const char* const names[] = { "Painel", "Texto", "Imagem", "Botão", "Barra" };
        return names[static_cast<int>(type)];
    }

    const char* UIAnchorName(UIAnchor anchor)
    {
        static const char* const names[] = { "Em cima, à esquerda", "Em cima, no meio", "Em cima, à direita",
                                             "No meio, à esquerda", "Centro", "No meio, à direita",
                                             "Embaixo, à esquerda", "Embaixo, no meio", "Embaixo, à direita" };
        return names[static_cast<int>(anchor)];
    }

    const char* UIActionName(UIAction action)
    {
        static const char* const names[] = { "Nenhuma", "Carregar cena", "Abrir outra tela", "Fechar esta tela", "Sair do jogo",
                                             "Avisar o Lua (UI.Clicked)" };
        return names[static_cast<int>(action)];
    }
}
