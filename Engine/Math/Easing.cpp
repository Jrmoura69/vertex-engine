#include "Easing.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Vertex
{
    namespace Easing
    {
        float Apply(Ease ease, float t)
        {
            t = std::clamp(t, 0.0f, 1.0f);
            constexpr float Pi = 3.14159265358979f;

            switch (ease)
            {
            case Ease::Linear: return t;
            case Ease::Smooth: return t * t * (3.0f - 2.0f * t);
            case Ease::Step: return t >= 1.0f ? 1.0f : 0.0f;
            case Ease::In: return t * t * t;
            case Ease::Out: { const float u = 1.0f - t; return 1.0f - u * u * u; }
            case Ease::Back:
            {
                const float c1 = 1.70158f, c3 = c1 + 1.0f;
                const float u = t - 1.0f;
                return 1.0f + c3 * u * u * u + c1 * u * u;
            }
            case Ease::Elastic:
                if (t <= 0.0f || t >= 1.0f) return t;
                return std::pow(2.0f, -10.0f * t) * std::sin((t * 10.0f - 0.75f) * (2.0f * Pi / 3.0f)) + 1.0f;
            case Ease::Bounce:
            {
                const float n = 7.5625f, d = 2.75f;
                if (t < 1.0f / d) return n * t * t;
                if (t < 2.0f / d) { t -= 1.5f / d; return n * t * t + 0.75f; }
                if (t < 2.5f / d) { t -= 2.25f / d; return n * t * t + 0.9375f; }
                t -= 2.625f / d;
                return n * t * t + 0.984375f;
            }
            default: return t;
            }
        }

        const char* Name(Ease ease)
        {
            static const char* names[] = { "Linear", "Suave", "Pular (sem caminho)", "Começar devagar", "Terminar devagar", "Passar e voltar",
                                           "Mola", "Quicar" };
            const int i = static_cast<int>(ease);
            return i >= 0 && i < static_cast<int>(Ease::Count) ? names[i] : "Suave";
        }

        const char* Id(Ease ease)
        {
            static const char* ids[] = { "linear", "smooth", "step", "in", "out", "back", "elastic", "bounce" };
            const int i = static_cast<int>(ease);
            return i >= 0 && i < static_cast<int>(Ease::Count) ? ids[i] : "smooth";
        }

        Ease FromId(const char* id, Ease fallback)
        {
            if (!id) return fallback;
            for (int i = 0; i < static_cast<int>(Ease::Count); ++i)
                if (std::strcmp(id, Id(static_cast<Ease>(i))) == 0) return static_cast<Ease>(i);
            return fallback;
        }
    }
}
