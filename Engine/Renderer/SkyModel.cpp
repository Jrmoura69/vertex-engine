#include "SkyModel.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    namespace
    {
        constexpr float Pi = 3.14159265358979f;
        constexpr float DegToRad = Pi / 180.0f;

        Vector3 RotateY(const Vector3& v, float angle)
        {
            const float c = std::cos(angle);
            const float s = std::sin(angle);
            return Vector3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c);
        }

        float Smooth(float a, float b, float x)
        {
            const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }
    }

    namespace SkyModel
    {
        Vector3 SunToward(const SkySettings& sky)
        {
            // Meio-dia (12 h): sol na altura maxima. 6 h e 18 h: no horizonte.
            float hours = std::fmod(sky.timeOfDay, 24.0f);
            if (hours < 0.0f) hours += 24.0f;
            const float hourAngle = (hours - 12.0f) / 12.0f * Pi;
            const float maxElevation = std::clamp(sky.sunMaxElevation, 5.0f, 90.0f) * DegToRad;
            const Vector3 toward(-std::sin(hourAngle), std::cos(hourAngle) * std::sin(maxElevation),
                                 std::cos(hourAngle) * std::cos(maxElevation));
            return RotateY(toward, sky.sunAzimuth * DegToRad).Normalized();
        }

        Vector3 Transmittance(float directionY, float turbidity)
        {
            // Massa de ar de Kasten-Young (quanto ar o raio atravessa).
            const float elevation = std::asin(std::clamp(directionY, -1.0f, 1.0f)) / DegToRad;
            const float zenith = 90.0f - std::max(elevation, -1.5f);
            const float cosZenith = std::cos(std::min(zenith, 90.0f) * DegToRad);
            const float airMass = 1.0f / (cosZenith + 0.50572f * std::pow(std::max(96.07995f - zenith, 0.5f), -1.6364f));
            // Rayleigh (azul espalha mais) e Mie (poeira, cresce com a turbidez).
            const Vector3 rayleigh(5.8e-6f * 8000.0f, 13.5e-6f * 8000.0f, 33.1e-6f * 8000.0f);
            const float mie = 2.0e-6f * 1200.0f * std::clamp(turbidity, 1.0f, 10.0f);
            return Vector3(std::exp(-(rayleigh.x + mie) * airMass), std::exp(-(rayleigh.y + mie) * airMass),
                           std::exp(-(rayleigh.z + mie) * airMass));
        }

        SunState ComputeSun(const SkySettings& sky)
        {
            SunState state;
            const Vector3 toward = SunToward(sky);
            state.elevation = std::asin(std::clamp(toward.y, -1.0f, 1.0f)) / DegToRad;

            // Sol: some de verdade um pouco abaixo do horizonte.
            const Vector3 t = Transmittance(toward.y, sky.turbidity);
            const float sunFade = Smooth(-4.0f, 2.0f, state.elevation);
            const float sunPower = 3.4f * sunFade;

            // Lua: do lado oposto, fraca e azulada.
            const float moonFade = Smooth(-2.0f, -10.0f, state.elevation);
            const float moonPower = 0.22f * moonFade;

            if (sunPower >= moonPower)
            {
                const float m = std::max(std::max(t.x, t.y), std::max(t.z, 1e-4f));
                state.direction = Vector3(-toward.x, -toward.y, -toward.z);
                state.color = Vector3(t.x / m, t.y / m, t.z / m);
                state.intensity = sunPower * (0.35f + 0.65f * m);
                state.night = false;
            }
            else
            {
                Vector3 moon(-toward.x, -toward.y, -toward.z);
                moon.y = std::max(moon.y, 0.2f);
                moon = moon.Normalized();
                state.direction = Vector3(-moon.x, -moon.y, -moon.z);
                state.color = Vector3(0.62f, 0.72f, 1.0f);
                state.intensity = moonPower;
                state.night = true;
            }

            return state;
        }

        void ProjectEquirect(const float* rgba, int width, int height, bool topRowUp, Vector3 out[9])
        {
            for (int k = 0; k < 9; ++k) out[k] = Vector3(0.0f, 0.0f, 0.0f);
            if (!rgba || width <= 0 || height <= 0) return;

            float totalWeight = 0.0f;

            for (int y = 0; y < height; ++y)
            {
                // theta: 0 em cima, pi embaixo.
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
                const float theta = (topRowUp ? v : 1.0f - v) * Pi;
                const float sinTheta = std::sin(theta);
                const float weight = sinTheta;   // area de cada pixel na esfera

                for (int x = 0; x < width; ++x)
                {
                    // Mesma convencao do shader: u = atan(z, x) / 2pi + 0.5
                    const float phi = ((static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 0.5f) * 2.0f * Pi;
                    const Vector3 d(sinTheta * std::cos(phi), std::cos(theta), sinTheta * std::sin(phi));
                    const float* p = rgba + (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
                    Vector3 c(p[0], p[1], p[2]);
                    if (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)) continue;
                    c = c * weight;

                    out[0] += c * 0.282095f;
                    out[1] += c * (0.488603f * d.y);
                    out[2] += c * (0.488603f * d.z);
                    out[3] += c * (0.488603f * d.x);
                    out[4] += c * (1.092548f * d.x * d.y);
                    out[5] += c * (1.092548f * d.y * d.z);
                    out[6] += c * (0.315392f * (3.0f * d.z * d.z - 1.0f));
                    out[7] += c * (1.092548f * d.x * d.z);
                    out[8] += c * (0.546274f * (d.x * d.x - d.y * d.y));
                    totalWeight += weight;
                }
            }

            if (totalWeight <= 0.0f) return;
            const float scale = 4.0f * Pi / totalWeight;
            for (int k = 0; k < 9; ++k) out[k] = out[k] * scale;
        }

        void RadianceToIrradiance(Vector3 sh[9])
        {
            // Convolucao com o cosseno (Ramamoorthi & Hanrahan), dividida por pi.
            const float a0 = 1.0f;          // pi / pi
            const float a1 = 2.0f / 3.0f;   // (2pi/3) / pi
            const float a2 = 0.25f;         // (pi/4) / pi
            sh[0] = sh[0] * a0;
            for (int k = 1; k < 4; ++k) sh[k] = sh[k] * a1;
            for (int k = 4; k < 9; ++k) sh[k] = sh[k] * a2;
        }

        Vector3 EvaluateSH(const Vector3 sh[9], const Vector3& n)
        {
            Vector3 c = sh[0] * 0.282095f + sh[1] * (0.488603f * n.y) + sh[2] * (0.488603f * n.z) + sh[3] * (0.488603f * n.x) +
                        sh[4] * (1.092548f * n.x * n.y) + sh[5] * (1.092548f * n.y * n.z) + sh[6] * (0.315392f * (3.0f * n.z * n.z - 1.0f)) +
                        sh[7] * (1.092548f * n.x * n.z) + sh[8] * (0.546274f * (n.x * n.x - n.y * n.y));
            return Vector3(std::max(c.x, 0.0f), std::max(c.y, 0.0f), std::max(c.z, 0.0f));
        }

        void LerpSH(const Vector3 a[9], const Vector3 b[9], float t, Vector3 out[9])
        {
            for (int k = 0; k < 9; ++k) out[k] = a[k] * (1.0f - t) + b[k] * t;
        }
    }
}
