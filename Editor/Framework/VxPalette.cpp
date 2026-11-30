#include "VxPalette.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace VertexEditor
{
    namespace
    {
        int HexDigit(char c)
        {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }

        VxColor Hex(const char* text)
        {
            VxColor c;
            VxColor::FromHex(text, c);
            return c;
        }

        const char* const Roles[] = { "background", "panel", "panelAlt", "accent", "selection", "text",
                                      "textMuted", "border", "success", "warning", "error" };
    }

    bool VxColor::FromHex(const std::string& raw, VxColor& out)
    {
        std::string text = raw;
        text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char ch) { return std::isspace(ch) != 0; }), text.end());

        if (!text.empty() && text[0] == '#')
        {
            text.erase(0, 1);
        }

        if (text.size() != 6 && text.size() != 8)
        {
            return false;
        }

        std::uint8_t parts[4] = { 0, 0, 0, 255 };

        for (size_t i = 0; i < text.size(); i += 2)
        {
            const int hi = HexDigit(text[i]);
            const int lo = HexDigit(text[i + 1]);

            if (hi < 0 || lo < 0)
            {
                return false;
            }

            parts[i / 2] = static_cast<std::uint8_t>(hi * 16 + lo);
        }

        out = VxColor{ parts[0], parts[1], parts[2], parts[3] };
        return true;
    }

    std::string VxColor::ToHex() const
    {
        char buffer[16];

        if (a == 255)
        {
            std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X", r, g, b);
        }
        else
        {
            std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X%02X", r, g, b, a);
        }

        return buffer;
    }

    VxColor VxColor::Mix(const VxColor& other, float t) const
    {
        t = std::clamp(t, 0.0f, 1.0f);
        auto mix = [t](std::uint8_t x, std::uint8_t y)
        {
            return static_cast<std::uint8_t>(std::lround(x + (static_cast<float>(y) - x) * t));
        };
        return VxColor{ mix(r, other.r), mix(g, other.g), mix(b, other.b), mix(a, other.a) };
    }

    float VxColor::Luminance() const
    {
        return (0.2126f * r + 0.7152f * g + 0.0722f * b) / 255.0f;
    }

    const std::vector<VxPalette>& VxPalette::Presets()
    {
        static const std::vector<VxPalette> presets = []()
        {
            std::vector<VxPalette> list;

            // Padrao da marca Vertex.
            VxPalette dark;
            dark.name = "Vertex Escuro";
            dark.background = Hex("#0A0F14");
            dark.panel = Hex("#111821");
            dark.panelAlt = Hex("#1A2330");
            dark.accent = Hex("#00B8FF");
            dark.selection = Hex("#0080FF");
            dark.text = Hex("#E5EDF5");
            dark.textMuted = Hex("#7D8B9C");
            dark.border = Hex("#243041");
            dark.success = Hex("#3DD68C");
            dark.warning = Hex("#FFB547");
            dark.error = Hex("#FF5C6C");
            list.push_back(dark);

            // Mais contraste (fundo preto, para salas escuras e projetores).
            VxPalette midnight = dark;
            midnight.name = "Meia-noite";
            midnight.background = Hex("#05080B");
            midnight.panel = Hex("#0B1017");
            midnight.panelAlt = Hex("#141C27");
            midnight.border = Hex("#1C2633");
            list.push_back(midnight);

            // Grafite neutro (menos azul nos paineis).
            VxPalette graphite = dark;
            graphite.name = "Grafite";
            graphite.background = Hex("#101112");
            graphite.panel = Hex("#17191C");
            graphite.panelAlt = Hex("#22252A");
            graphite.border = Hex("#2C3036");
            graphite.textMuted = Hex("#8A9099");
            list.push_back(graphite);

            // Claro.
            VxPalette light;
            light.name = "Vertex Claro";
            light.background = Hex("#DCE3EA");
            light.panel = Hex("#EEF2F6");
            light.panelAlt = Hex("#E2E8EF");
            light.accent = Hex("#0094D6");
            light.selection = Hex("#0072E5");
            light.text = Hex("#18212C");
            light.textMuted = Hex("#66727F");
            light.border = Hex("#C3CCD6");
            light.success = Hex("#1E9E5A");
            light.warning = Hex("#C77A00");
            light.error = Hex("#D93445");
            light.light = true;
            list.push_back(light);

            return list;
        }();

        return presets;
    }

    const VxPalette* VxPalette::FindPreset(const std::string& name)
    {
        for (const VxPalette& palette : Presets())
        {
            if (palette.name == name) return &palette;
        }

        return nullptr;
    }

    const char* const* VxPalette::RoleNames(int& count)
    {
        count = static_cast<int>(sizeof(Roles) / sizeof(Roles[0]));
        return Roles;
    }

    VxColor* VxPalette::Role(const std::string& role)
    {
        VxColor* colors[] = { &background, &panel, &panelAlt, &accent, &selection, &text,
                              &textMuted, &border, &success, &warning, &error };

        for (size_t i = 0; i < sizeof(Roles) / sizeof(Roles[0]); ++i)
        {
            if (role == Roles[i]) return colors[i];
        }

        return nullptr;
    }

    std::vector<std::pair<std::string, std::string>> VxPalette::ToPairs() const
    {
        std::vector<std::pair<std::string, std::string>> pairs;
        VxPalette copy = *this;

        for (const char* role : Roles)
        {
            pairs.emplace_back(role, copy.Role(role)->ToHex());
        }

        return pairs;
    }

    int VxPalette::FromPairs(const std::vector<std::pair<std::string, std::string>>& pairs)
    {
        int applied = 0;

        for (const auto& pair : pairs)
        {
            VxColor* target = Role(pair.first);
            VxColor color;

            if (target && VxColor::FromHex(pair.second, color))
            {
                *target = color;
                ++applied;
            }
        }

        light = background.Luminance() > 0.5f;
        return applied;
    }
}
