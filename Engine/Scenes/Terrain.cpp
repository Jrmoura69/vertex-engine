#include "Terrain.h"

#include "../Rendering/Mesh.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdint>

namespace Vertex
{
    namespace
    {
        float Hash(int x, int z, unsigned int seed)
        {
            std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(z) * 668265263u + seed * 2246822519u;
            h = (h ^ (h >> 13)) * 1274126177u;
            h ^= h >> 16;
            return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
        }

        float Smooth(float t)
        {
            return t * t * (3.0f - 2.0f * t);
        }

        float ValueNoise(float x, float z, unsigned int seed)
        {
            const int x0 = static_cast<int>(std::floor(x));
            const int z0 = static_cast<int>(std::floor(z));
            const float tx = Smooth(x - static_cast<float>(x0));
            const float tz = Smooth(z - static_cast<float>(z0));

            const float a = Hash(x0, z0, seed);
            const float b = Hash(x0 + 1, z0, seed);
            const float c = Hash(x0, z0 + 1, seed);
            const float d = Hash(x0 + 1, z0 + 1, seed);

            return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
        }

        const char* Base64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        std::string EncodeBase64(const std::vector<unsigned char>& bytes)
        {
            std::string text;
            text.reserve((bytes.size() + 2) / 3 * 4);

            for (size_t i = 0; i < bytes.size(); i += 3)
            {
                const std::uint32_t chunk = (static_cast<std::uint32_t>(bytes[i]) << 16) |
                                            ((i + 1 < bytes.size() ? static_cast<std::uint32_t>(bytes[i + 1]) : 0u) << 8) |
                                            (i + 2 < bytes.size() ? static_cast<std::uint32_t>(bytes[i + 2]) : 0u);

                text += Base64Chars[(chunk >> 18) & 63];
                text += Base64Chars[(chunk >> 12) & 63];
                text += i + 1 < bytes.size() ? Base64Chars[(chunk >> 6) & 63] : '=';
                text += i + 2 < bytes.size() ? Base64Chars[chunk & 63] : '=';
            }

            return text;
        }

        std::vector<unsigned char> DecodeBase64(const std::string& text)
        {
            int table[256];
            std::fill(std::begin(table), std::end(table), -1);

            for (int i = 0; i < 64; ++i)
            {
                table[static_cast<unsigned char>(Base64Chars[i])] = i;
            }

            std::vector<unsigned char> bytes;
            bytes.reserve(text.size() * 3 / 4);
            std::uint32_t buffer = 0;
            int bits = 0;

            for (char c : text)
            {
                if (c == '=')
                {
                    break;
                }

                const int value = table[static_cast<unsigned char>(c)];

                if (value < 0)
                {
                    continue; // quebras de linha, espacos
                }

                buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
                bits += 6;

                if (bits >= 8)
                {
                    bits -= 8;
                    bytes.push_back(static_cast<unsigned char>((buffer >> bits) & 0xFF));
                }
            }

            return bytes;
        }

        // Cada mudanca na pintura ganha um numero novo (unico entre todos os
        // terrenos), para o renderer saber quando reenviar.
        unsigned int NextSplatVersion()
        {
            static unsigned int counter = 0;
            return ++counter;
        }

        // Ruido com oitavas (0 a 1).
        float Fbm(float x, float z, unsigned int seed)
        {
            float value = 0.0f;
            float amplitude = 1.0f;
            float total = 0.0f;
            float frequency = 1.0f;

            for (int octave = 0; octave < 4; ++octave)
            {
                value += ValueNoise(x * frequency, z * frequency, seed + static_cast<unsigned int>(octave) * 131u) * amplitude;
                total += amplitude;
                amplitude *= 0.5f;
                frequency *= 2.0f;
            }

            return value / total;
        }
    }

    float Terrain::Spacing() const
    {
        return size / static_cast<float>(std::max(resolution - 1, 1));
    }

    float Terrain::Sample(int x, int z) const
    {
        if (heights.empty())
        {
            return 0.0f;
        }

        x = std::clamp(x, 0, resolution - 1);
        z = std::clamp(z, 0, resolution - 1);
        return heights[static_cast<size_t>(z * resolution + x)];
    }

    void Terrain::Flatten(float value01)
    {
        heights.assign(static_cast<size_t>(resolution * resolution), std::clamp(value01, 0.0f, 1.0f));
    }

    void Terrain::Resize(int newResolution)
    {
        newResolution = std::clamp(newResolution, 2, 1025);

        if (heights.empty())
        {
            resolution = newResolution;
            Flatten(0.0f);
            return;
        }

        std::vector<float> resized(static_cast<size_t>(newResolution * newResolution));

        for (int z = 0; z < newResolution; ++z)
        {
            for (int x = 0; x < newResolution; ++x)
            {
                const float fx = static_cast<float>(x) / static_cast<float>(newResolution - 1) * static_cast<float>(resolution - 1);
                const float fz = static_cast<float>(z) / static_cast<float>(newResolution - 1) * static_cast<float>(resolution - 1);
                const int x0 = static_cast<int>(fx);
                const int z0 = static_cast<int>(fz);
                const float tx = fx - static_cast<float>(x0);
                const float tz = fz - static_cast<float>(z0);
                const float a = Sample(x0, z0) + (Sample(x0 + 1, z0) - Sample(x0, z0)) * tx;
                const float b = Sample(x0, z0 + 1) + (Sample(x0 + 1, z0 + 1) - Sample(x0, z0 + 1)) * tx;
                resized[static_cast<size_t>(z * newResolution + x)] = a + (b - a) * tz;
            }
        }

        // Pintura e buracos: o ponto mais perto.
        const int oldResolution = resolution;

        if (!splat.empty())
        {
            std::vector<unsigned char> newSplat(static_cast<size_t>(newResolution * newResolution) * MaxLayers);

            for (int z = 0; z < newResolution; ++z)
            {
                for (int x = 0; x < newResolution; ++x)
                {
                    const int ox = std::clamp(static_cast<int>(std::lround(static_cast<float>(x) / (newResolution - 1) * (oldResolution - 1))), 0, oldResolution - 1);
                    const int oz = std::clamp(static_cast<int>(std::lround(static_cast<float>(z) / (newResolution - 1) * (oldResolution - 1))), 0, oldResolution - 1);
                    std::copy_n(&splat[static_cast<size_t>(oz * oldResolution + ox) * MaxLayers], MaxLayers, &newSplat[static_cast<size_t>(z * newResolution + x) * MaxLayers]);
                }
            }

            splat = std::move(newSplat);
        }

        if (!holes.empty())
        {
            const int oldCells = oldResolution - 1;
            const int newCells = newResolution - 1;
            std::vector<unsigned char> newHoles(static_cast<size_t>(newCells * newCells), 0);

            for (int z = 0; z < newCells; ++z)
            {
                for (int x = 0; x < newCells; ++x)
                {
                    const int ox = std::clamp(static_cast<int>((static_cast<float>(x) + 0.5f) / newCells * oldCells), 0, oldCells - 1);
                    const int oz = std::clamp(static_cast<int>((static_cast<float>(z) + 0.5f) / newCells * oldCells), 0, oldCells - 1);
                    newHoles[static_cast<size_t>(z * newCells + x)] = holes[static_cast<size_t>(oz * oldCells + ox)];
                }
            }

            holes = std::move(newHoles);
        }

        resolution = newResolution;
        heights = std::move(resized);
        TouchSplat();
    }

    void Terrain::GenerateHills(unsigned int seed, float roughness, float scale)
    {
        if (static_cast<int>(heights.size()) != resolution * resolution)
        {
            Flatten(0.0f);
        }

        roughness = std::clamp(roughness, 0.0f, 1.0f);
        const float base = 3.0f * std::max(scale, 0.05f);
        float minimum = 1e9f;
        float maximum = -1e9f;

        for (int z = 0; z < resolution; ++z)
        {
            for (int x = 0; x < resolution; ++x)
            {
                const float u = static_cast<float>(x) / static_cast<float>(resolution - 1);
                const float v = static_cast<float>(z) / static_cast<float>(resolution - 1);

                float value = 0.0f;
                float amplitude = 1.0f;
                float frequency = base;
                float total = 0.0f;

                for (int octave = 0; octave < 5; ++octave)
                {
                    value += ValueNoise(u * frequency, v * frequency, seed + static_cast<unsigned int>(octave) * 101u) * amplitude;
                    total += amplitude;
                    amplitude *= 0.35f + roughness * 0.3f;
                    frequency *= 2.0f;
                }

                value /= total;
                heights[static_cast<size_t>(z * resolution + x)] = value;
                minimum = std::min(minimum, value);
                maximum = std::max(maximum, value);
            }
        }

        // Estica para usar de 0 a 1 (e deixa os vales mais planos).
        const float range = std::max(maximum - minimum, 1e-5f);

        for (float& h : heights)
        {
            const float t = (h - minimum) / range;
            h = t * t * (3.0f - 2.0f * t) * 0.85f + t * 0.15f;
        }
    }

    void Terrain::FromImage(const unsigned char* rgba, int width, int height)
    {
        if (!rgba || width <= 0 || height <= 0)
        {
            return;
        }

        heights.assign(static_cast<size_t>(resolution * resolution), 0.0f);

        for (int z = 0; z < resolution; ++z)
        {
            for (int x = 0; x < resolution; ++x)
            {
                const int px = std::clamp(static_cast<int>(static_cast<float>(x) / (resolution - 1) * (width - 1) + 0.5f), 0, width - 1);
                const int pz = std::clamp(static_cast<int>(static_cast<float>(z) / (resolution - 1) * (height - 1) + 0.5f), 0, height - 1);
                const unsigned char* p = rgba + (static_cast<size_t>(pz) * static_cast<size_t>(width) + static_cast<size_t>(px)) * 4;
                heights[static_cast<size_t>(z * resolution + x)] = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
            }
        }
    }

    bool Terrain::Contains(float x, float z) const
    {
        const float half = size * 0.5f;
        return x >= -half && x <= half && z >= -half && z <= half;
    }

    float Terrain::HeightAt(float x, float z) const
    {
        if (heights.empty() || resolution < 2)
        {
            return 0.0f;
        }

        const float half = size * 0.5f;
        const float fx = std::clamp((x + half) / Spacing(), 0.0f, static_cast<float>(resolution - 1));
        const float fz = std::clamp((z + half) / Spacing(), 0.0f, static_cast<float>(resolution - 1));
        const int x0 = std::min(static_cast<int>(fx), resolution - 2);
        const int z0 = std::min(static_cast<int>(fz), resolution - 2);
        const float tx = fx - static_cast<float>(x0);
        const float tz = fz - static_cast<float>(z0);

        // Mesmos triangulos da malha (diagonal do canto 0 ao 3).
        const float h00 = Sample(x0, z0);
        const float h10 = Sample(x0 + 1, z0);
        const float h01 = Sample(x0, z0 + 1);
        const float h11 = Sample(x0 + 1, z0 + 1);

        float h;

        if (tx >= tz)
        {
            h = h00 + (h10 - h00) * tx + (h11 - h10) * tz;
        }
        else
        {
            h = h00 + (h11 - h01) * tx + (h01 - h00) * tz;
        }

        return h * maxHeight;
    }

    Vector3 Terrain::NormalAt(float x, float z) const
    {
        const float d = Spacing();
        const float left = HeightAt(x - d, z);
        const float right = HeightAt(x + d, z);
        const float back = HeightAt(x, z - d);
        const float front = HeightAt(x, z + d);

        return Vector3(left - right, 2.0f * d, back - front).Normalized();
    }

    bool Terrain::IsHole(float x, float z) const
    {
        if (holes.empty() || resolution < 2)
        {
            return false;
        }

        const float half = size * 0.5f;
        const int cells = resolution - 1;
        const int cx = static_cast<int>(std::floor((x + half) / Spacing()));
        const int cz = static_cast<int>(std::floor((z + half) / Spacing()));

        if (cx < 0 || cz < 0 || cx >= cells || cz >= cells)
        {
            return false;
        }

        return holes[static_cast<size_t>(cz * cells + cx)] != 0;
    }

    bool Terrain::HasHoles() const
    {
        return std::any_of(holes.begin(), holes.end(), [](unsigned char h) { return h != 0; });
    }

    void Terrain::BrushMask::FromImage(const unsigned char* rgba, int imageWidth, int imageHeight)
    {
        width = 0;
        height = 0;
        values.clear();

        if (!rgba || imageWidth <= 0 || imageHeight <= 0)
        {
            return;
        }

        // Ate 256 x 256 (o pincel nao precisa de mais).
        const int w = std::min(imageWidth, 256);
        const int h = std::min(imageHeight, 256);
        values.resize(static_cast<size_t>(w * h));

        // Com transparencia: o alfa decide; sem: o brilho.
        bool hasAlpha = false;

        for (int i = 0; i < imageWidth * imageHeight && !hasAlpha; ++i)
        {
            hasAlpha = rgba[i * 4 + 3] < 250;
        }

        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const int px = std::min(imageWidth - 1, x * imageWidth / w);
                const int py = std::min(imageHeight - 1, y * imageHeight / h);
                const unsigned char* p = rgba + (static_cast<size_t>(py) * static_cast<size_t>(imageWidth) + static_cast<size_t>(px)) * 4;
                const float brightness = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
                values[static_cast<size_t>(y * w + x)] = hasAlpha ? (p[3] / 255.0f) * brightness : brightness;
            }
        }

        width = w;
        height = h;
    }

    float Terrain::BrushMask::Sample(float u, float v) const
    {
        if (!IsValid() || u < 0.0f || v < 0.0f || u > 1.0f || v > 1.0f)
        {
            return 0.0f;
        }

        const float fx = u * static_cast<float>(width - 1);
        const float fy = v * static_cast<float>(height - 1);
        const int x0 = std::min(static_cast<int>(fx), width - 1);
        const int y0 = std::min(static_cast<int>(fy), height - 1);
        const int x1 = std::min(x0 + 1, width - 1);
        const int y1 = std::min(y0 + 1, height - 1);
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);
        auto at = [&](int x, int y) { return values[static_cast<size_t>(y * width + x)]; };
        const float a = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * tx;
        const float b = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * tx;
        return a + (b - a) * ty;
    }

    float Terrain::BrushWeight(float dx, float dz, const BrushSettings& settings)
    {
        if (settings.radius <= 0.0f)
        {
            return 0.0f;
        }

        // Gira o ponto para o espaco do pincel (para quadrado e mascara).
        const float angle = settings.rotation * 3.14159265f / 180.0f;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        const float u = (dx * c + dz * s) / settings.radius;   // -1 a 1
        const float v = (-dx * s + dz * c) / settings.radius;

        const bool shaped = settings.square || (settings.mask && settings.mask->IsValid());
        const float distance = shaped ? std::max(std::fabs(u), std::fabs(v)) : std::sqrt(u * u + v * v);

        if (distance > 1.0f)
        {
            return 0.0f;
        }

        // Borda: falloff 0 = dura; 1 = suave desde o centro.
        const float falloff = std::clamp(settings.falloff, 0.0f, 1.0f);
        const float inner = 1.0f - falloff;
        float weight = 1.0f;

        if (distance > inner && falloff > 1e-4f)
        {
            weight = Smooth(1.0f - (distance - inner) / falloff);
        }

        if (settings.mask && settings.mask->IsValid())
        {
            weight *= settings.mask->Sample(u * 0.5f + 0.5f, v * 0.5f + 0.5f);
        }

        return weight;
    }

    void Terrain::ApplyBrush(Brush brush, float x, float z, float radius, float strength, float deltaTime, float flattenTarget01)
    {
        BrushSettings settings;
        settings.radius = radius;
        settings.strength = strength;
        settings.falloff = 1.0f;
        settings.flattenTarget01 = flattenTarget01;
        ApplyBrush(brush, x, z, settings, deltaTime);
    }

    void Terrain::ApplyBrush(Brush brush, float x, float z, const BrushSettings& settings, float deltaTime)
    {
        if (heights.empty() || settings.radius <= 0.0f || resolution < 2)
        {
            return;
        }

        const float half = size * 0.5f;
        const float spacing = Spacing();
        const int cx = static_cast<int>(std::round((x + half) / spacing));
        const int cz = static_cast<int>(std::round((z + half) / spacing));
        // Pincel quadrado girado chega ate a diagonal.
        const int reach = static_cast<int>(std::ceil(settings.radius * 1.4143f / spacing)) + 1;
        const float height = std::max(maxHeight, 0.001f);
        const float amount = settings.strength * deltaTime / height;

        // Inverter (Ctrl): subir <-> descer.
        if (settings.invert && brush == Brush::Raise) brush = Brush::Lower;
        else if (settings.invert && brush == Brush::Lower) brush = Brush::Raise;

        const int minX = std::max(cx - reach, 0);
        const int maxX = std::min(cx + reach, resolution - 1);
        const int minZ = std::max(cz - reach, 0);
        const int maxZ = std::min(cz + reach, resolution - 1);

        if (minX > maxX || minZ > maxZ)
        {
            return;
        }

        // ---- Buraco: por quadradinho (centro do quadrado) ----
        if (brush == Brush::Hole)
        {
            const int cells = resolution - 1;

            if (holes.size() != static_cast<size_t>(cells * cells))
            {
                holes.assign(static_cast<size_t>(cells * cells), 0);
            }

            for (int gz = std::max(minZ, 0); gz <= std::min(maxZ, cells - 1); ++gz)
            {
                for (int gx = std::max(minX, 0); gx <= std::min(maxX, cells - 1); ++gx)
                {
                    const float dx = (static_cast<float>(gx) + 0.5f) * spacing - half - x;
                    const float dz = (static_cast<float>(gz) + 0.5f) * spacing - half - z;

                    if (BrushWeight(dx, dz, settings) > 0.35f)
                    {
                        holes[static_cast<size_t>(gz * cells + gx)] = settings.invert ? 0 : 1;
                    }
                }
            }

            return;
        }

        // ---- Pintar: muda os pesos da camada ----
        if (brush == Brush::Paint)
        {
            const int layerCount = static_cast<int>(layers.size());

            if (layerCount == 0 || settings.paintLayer < 0 || settings.paintLayer >= layerCount)
            {
                return;
            }

            EnsureSplat();
            const int layer = settings.paintLayer;
            const float rate = std::min(1.0f, settings.strength * deltaTime * 0.6f);

            for (int gz = minZ; gz <= maxZ; ++gz)
            {
                for (int gx = minX; gx <= maxX; ++gx)
                {
                    const float dx = static_cast<float>(gx) * spacing - half - x;
                    const float dz = static_cast<float>(gz) * spacing - half - z;
                    const float weight = BrushWeight(dx, dz, settings);

                    if (weight <= 0.0f)
                    {
                        continue;
                    }

                    unsigned char* pixel = &splat[static_cast<size_t>(gz * resolution + gx) * MaxLayers];
                    float w[MaxLayers];
                    for (int i = 0; i < MaxLayers; ++i) w[i] = i < layerCount ? pixel[i] / 255.0f : 0.0f;

                    const float target = settings.invert ? 0.0f : 1.0f;
                    const float t = std::min(1.0f, rate * weight);
                    w[layer] += (target - w[layer]) * t;

                    // As outras camadas dividem o resto (somando 1).
                    float others = 0.0f;
                    for (int i = 0; i < layerCount; ++i) if (i != layer) others += w[i];
                    const float rest = std::max(0.0f, 1.0f - w[layer]);

                    if (others > 1e-4f)
                    {
                        for (int i = 0; i < layerCount; ++i) if (i != layer) w[i] *= rest / others;
                    }
                    else if (rest > 1e-4f)
                    {
                        // Apagando sem outra camada por baixo: volta para a base.
                        const int fallback = layer == 0 ? (layerCount > 1 ? 1 : 0) : 0;
                        if (fallback != layer) w[fallback] = rest; else w[layer] = 1.0f;
                    }

                    int total = 0;
                    for (int i = 0; i < MaxLayers; ++i)
                    {
                        pixel[i] = static_cast<unsigned char>(i < layerCount ? std::clamp(static_cast<int>(std::lround(w[i] * 255.0f)), 0, 255) : 0);
                        total += pixel[i];
                    }

                    // Corrige o arredondamento na camada pintada.
                    if (total != 255 && total > 0)
                    {
                        pixel[layer] = static_cast<unsigned char>(std::clamp(static_cast<int>(pixel[layer]) + 255 - total, 0, 255));
                    }
                }
            }

            TouchSplat();
            return;
        }

        if (maxHeight <= 0.0f)
        {
            return;
        }

        const bool needsCopy = brush == Brush::Smooth || brush == Brush::Erode;
        const std::vector<float> before = needsCopy ? heights : std::vector<float>();
        auto at = [&](int ix, int iz)
        {
            ix = std::clamp(ix, 0, resolution - 1);
            iz = std::clamp(iz, 0, resolution - 1);
            return before[static_cast<size_t>(iz * resolution + ix)];
        };

        for (int gz = minZ; gz <= maxZ; ++gz)
        {
            for (int gx = minX; gx <= maxX; ++gx)
            {
                const float dx = static_cast<float>(gx) * spacing - half - x;
                const float dz = static_cast<float>(gz) * spacing - half - z;
                const float weight = BrushWeight(dx, dz, settings);

                if (weight <= 0.0f)
                {
                    continue;
                }

                float& h = heights[static_cast<size_t>(gz * resolution + gx)];

                switch (brush)
                {
                case Brush::Raise:
                    h += amount * weight;
                    break;
                case Brush::Lower:
                    h -= amount * weight;
                    break;
                case Brush::Flatten:
                    h += (settings.flattenTarget01 - h) * std::min(1.0f, amount * 8.0f * weight);
                    break;
                case Brush::Smooth:
                {
                    const float average = (at(gx - 1, gz) + at(gx + 1, gz) + at(gx, gz - 1) + at(gx, gz + 1) + at(gx, gz) * 4.0f) / 8.0f;
                    h += (average - h) * std::min(1.0f, amount * 20.0f * weight);
                    break;
                }
                case Brush::Noise:
                {
                    // O mesmo desenho no mesmo lugar: repetir aprofunda.
                    const float px = static_cast<float>(gx) * spacing - half;
                    const float pz = static_cast<float>(gz) * spacing - half;
                    const float scale = std::max(settings.noiseScale, spacing);
                    const float n = Fbm(px / scale, pz / scale, settings.noiseSeed) * 2.0f - 1.0f;
                    h += n * amount * weight * (settings.invert ? -1.0f : 1.0f);
                    break;
                }
                case Brush::Terrace:
                {
                    const float step = std::max(settings.terraceStep, 0.05f) / height;
                    const float level = h / step;
                    const float base = std::floor(level);
                    // Degrau com a borda um pouco arredondada.
                    const float t = level - base;
                    const float shaped = base + Smooth(std::clamp((t - 0.82f) / 0.18f, 0.0f, 1.0f));
                    h += (shaped * step - h) * std::min(1.0f, amount * 6.0f * weight);
                    break;
                }
                case Brush::Erode:
                {
                    // Erosao termica: onde a encosta e mais inclinada que o
                    // limite, a terra desce para o vizinho mais baixo.
                    const float talus = spacing * 0.55f / height;  // ~29 graus
                    float lowest = at(gx, gz);
                    int lx = gx;
                    int lz = gz;

                    for (int oz = -1; oz <= 1; ++oz)
                    {
                        for (int ox = -1; ox <= 1; ++ox)
                        {
                            if ((ox || oz) && at(gx + ox, gz + oz) < lowest)
                            {
                                lowest = at(gx + ox, gz + oz);
                                lx = gx + ox;
                                lz = gz + oz;
                            }
                        }
                    }

                    const float difference = at(gx, gz) - lowest;

                    if (difference > talus && (lx != gx || lz != gz))
                    {
                        const float moved = (difference - talus) * 0.5f * std::min(1.0f, amount * 25.0f * weight);
                        h -= moved;

                        if (lx >= 0 && lz >= 0 && lx < resolution && lz < resolution)
                        {
                            heights[static_cast<size_t>(lz * resolution + lx)] += moved;
                        }
                    }

                    // E alisa um pouco (aparencia de chuva levando a terra).
                    const float average = (at(gx - 1, gz) + at(gx + 1, gz) + at(gx, gz - 1) + at(gx, gz + 1)) * 0.25f;
                    h += (average - h) * std::min(1.0f, amount * 2.0f * weight);
                    break;
                }
                default:
                    break;
                }
            }
        }

        // Limita depois (a erosao mexe nos vizinhos).
        for (int gz = std::max(minZ - 1, 0); gz <= std::min(maxZ + 1, resolution - 1); ++gz)
        {
            for (int gx = std::max(minX - 1, 0); gx <= std::min(maxX + 1, resolution - 1); ++gx)
            {
                float& h = heights[static_cast<size_t>(gz * resolution + gx)];
                h = std::clamp(h, 0.0f, 1.0f);
            }
        }
    }

    void Terrain::ApplyRamp(const Vector3& a, const Vector3& b, float width, float falloff)
    {
        if (heights.empty() || resolution < 2 || maxHeight <= 0.0f || width <= 0.0f)
        {
            return;
        }

        const float half = size * 0.5f;
        const float spacing = Spacing();
        const float abx = b.x - a.x;
        const float abz = b.z - a.z;
        const float length2 = abx * abx + abz * abz;
        const float halfWidth = width * 0.5f;
        const float edge = std::max(halfWidth * std::clamp(falloff, 0.0f, 1.0f), spacing);

        for (int gz = 0; gz < resolution; ++gz)
        {
            for (int gx = 0; gx < resolution; ++gx)
            {
                const float px = static_cast<float>(gx) * spacing - half;
                const float pz = static_cast<float>(gz) * spacing - half;
                const float t = length2 > 1e-6f ? std::clamp(((px - a.x) * abx + (pz - a.z) * abz) / length2, 0.0f, 1.0f) : 0.0f;
                const float qx = a.x + abx * t;
                const float qz = a.z + abz * t;
                const float distance = std::sqrt((px - qx) * (px - qx) + (pz - qz) * (pz - qz));

                if (distance > halfWidth + edge)
                {
                    continue;
                }

                const float weight = distance <= halfWidth ? 1.0f : Smooth(1.0f - (distance - halfWidth) / edge);
                const float target = std::clamp((a.y + (b.y - a.y) * t) / maxHeight, 0.0f, 1.0f);
                float& h = heights[static_cast<size_t>(gz * resolution + gx)];
                h += (target - h) * weight;
            }
        }
    }

    // ---------------------------------------------------------------
    // Camadas
    // ---------------------------------------------------------------

    void Terrain::TouchSplat()
    {
        splatVersion = NextSplatVersion();
    }

    void Terrain::EnsureSplat()
    {
        const size_t wanted = static_cast<size_t>(resolution * resolution) * MaxLayers;

        if (splat.size() != wanted)
        {
            splat.assign(wanted, 0);

            for (size_t i = 0; i < splat.size(); i += MaxLayers)
            {
                splat[i] = 255; // tudo na primeira camada
            }

            TouchSplat();
        }
    }

    int Terrain::AddLayer(const std::string& texture, float tiling)
    {
        if (static_cast<int>(layers.size()) >= MaxLayers)
        {
            return -1;
        }

        Layer layer;
        layer.texture = texture;
        layer.tiling = std::max(tiling, 0.1f);
        layers.push_back(layer);
        EnsureSplat();
        TouchSplat();
        return static_cast<int>(layers.size()) - 1;
    }

    void Terrain::RemoveLayer(int index)
    {
        const int count = static_cast<int>(layers.size());

        if (index < 0 || index >= count)
        {
            return;
        }

        layers.erase(layers.begin() + index);

        if (!splat.empty())
        {
            // Tira o canal e passa os seguintes para tras; o peso perdido
            // vai para a primeira camada que sobrou.
            for (size_t i = 0; i + MaxLayers - 1 < splat.size(); i += MaxLayers)
            {
                const int lost = splat[i + static_cast<size_t>(index)];

                for (int c = index; c < MaxLayers - 1; ++c)
                {
                    splat[i + static_cast<size_t>(c)] = splat[i + static_cast<size_t>(c + 1)];
                }

                splat[i + MaxLayers - 1] = 0;

                if (!layers.empty())
                {
                    splat[i] = static_cast<unsigned char>(std::min(255, splat[i] + lost));
                }
            }
        }

        if (layers.empty())
        {
            splat.clear();
        }

        TouchSplat();
    }

    void Terrain::FillLayer(int index)
    {
        if (index < 0 || index >= static_cast<int>(layers.size()))
        {
            return;
        }

        EnsureSplat();

        for (size_t i = 0; i < splat.size(); i += MaxLayers)
        {
            for (int c = 0; c < MaxLayers; ++c)
            {
                splat[i + static_cast<size_t>(c)] = c == index ? 255 : 0;
            }
        }

        TouchSplat();
    }

    void Terrain::LayerWeights(float x, float z, float out[MaxLayers]) const
    {
        for (int i = 0; i < MaxLayers; ++i) out[i] = 0.0f;

        const int count = static_cast<int>(layers.size());

        if (count == 0)
        {
            return;
        }

        if (splat.size() != static_cast<size_t>(resolution * resolution) * MaxLayers)
        {
            out[0] = 1.0f;
            return;
        }

        const float half = size * 0.5f;
        const float fx = std::clamp((x + half) / Spacing(), 0.0f, static_cast<float>(resolution - 1));
        const float fz = std::clamp((z + half) / Spacing(), 0.0f, static_cast<float>(resolution - 1));
        const int x0 = std::min(static_cast<int>(fx), resolution - 2);
        const int z0 = std::min(static_cast<int>(fz), resolution - 2);
        const float tx = fx - static_cast<float>(x0);
        const float tz = fz - static_cast<float>(z0);

        for (int c = 0; c < count; ++c)
        {
            auto w = [&](int ix, int iz) { return splat[static_cast<size_t>(iz * resolution + ix) * MaxLayers + static_cast<size_t>(c)] / 255.0f; };
            const float a = w(x0, z0) + (w(x0 + 1, z0) - w(x0, z0)) * tx;
            const float b = w(x0, z0 + 1) + (w(x0 + 1, z0 + 1) - w(x0, z0 + 1)) * tx;
            out[c] = a + (b - a) * tz;
        }
    }

    int Terrain::DominantLayer(float x, float z) const
    {
        if (layers.empty())
        {
            return -1;
        }

        float w[MaxLayers];
        LayerWeights(x, z, w);
        return static_cast<int>(std::max_element(w, w + layers.size()) - w);
    }

    void Terrain::AutoPaint(const AutoPaintRules& rules)
    {
        const int count = static_cast<int>(layers.size());

        if (count == 0 || heights.empty())
        {
            return;
        }

        EnsureSplat();
        auto valid = [count](int layer) { return layer >= 0 && layer < count; };
        const int base = valid(rules.baseLayer) ? rules.baseLayer : 0;
        const float blend = std::clamp(rules.blend, 0.01f, 1.0f);
        const float half = size * 0.5f;
        const float spacing = Spacing();

        for (int gz = 0; gz < resolution; ++gz)
        {
            for (int gx = 0; gx < resolution; ++gx)
            {
                const float px = static_cast<float>(gx) * spacing - half;
                const float pz = static_cast<float>(gz) * spacing - half;
                const float heightMeters = Sample(gx, gz) * maxHeight;
                const Vector3 normal = NormalAt(px, pz);
                const float slope = std::acos(std::clamp(normal.y, -1.0f, 1.0f)) * 180.0f / 3.14159265f;

                float w[MaxLayers] = {};
                w[base] = 1.0f;

                auto apply = [&](int layer, float amount)
                {
                    if (!valid(layer) || amount <= 0.0f) return;
                    amount = std::clamp(amount, 0.0f, 1.0f);
                    for (int i = 0; i < count; ++i) w[i] *= 1.0f - amount;
                    w[layer] += amount;
                };

                // Transicoes suaves (blend controla a largura).
                apply(rules.lowLayer, Smooth(std::clamp((rules.lowHeight - heightMeters) / (blend * 1.5f) + 0.5f, 0.0f, 1.0f)));
                apply(rules.highLayer, Smooth(std::clamp((heightMeters - rules.highHeight) / (blend * 3.0f) + 0.5f, 0.0f, 1.0f)));
                apply(rules.slopeLayer, Smooth(std::clamp((slope - rules.slopeDegrees) / (blend * 12.0f) + 0.5f, 0.0f, 1.0f)));

                unsigned char* pixel = &splat[static_cast<size_t>(gz * resolution + gx) * MaxLayers];
                int total = 0;
                int biggest = base;

                for (int i = 0; i < MaxLayers; ++i)
                {
                    pixel[i] = static_cast<unsigned char>(i < count ? std::clamp(static_cast<int>(std::lround(w[i] * 255.0f)), 0, 255) : 0);
                    total += pixel[i];
                    if (pixel[i] > pixel[biggest]) biggest = i;
                }

                if (total != 255)
                {
                    pixel[biggest] = static_cast<unsigned char>(std::clamp(static_cast<int>(pixel[biggest]) + 255 - total, 0, 255));
                }
            }
        }

        TouchSplat();
    }

    void Terrain::BuildMesh(Mesh& mesh) const
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;

        if (resolution < 2 || static_cast<int>(heights.size()) != resolution * resolution)
        {
            mesh.SetVertices(vertices);
            mesh.SetIndices(indices);
            return;
        }

        const float half = size * 0.5f;
        const float spacing = Spacing();
        vertices.reserve(static_cast<size_t>(resolution * resolution));

        for (int z = 0; z < resolution; ++z)
        {
            for (int x = 0; x < resolution; ++x)
            {
                const float px = static_cast<float>(x) * spacing - half;
                const float pz = static_cast<float>(z) * spacing - half;

                // Normal pelas diferencas dos vizinhos.
                const float left = Sample(x - 1, z) * maxHeight;
                const float right = Sample(x + 1, z) * maxHeight;
                const float back = Sample(x, z - 1) * maxHeight;
                const float front = Sample(x, z + 1) * maxHeight;
                const Vector3 normal = Vector3(left - right, 2.0f * spacing, back - front).Normalized();

                Vertex vertex(Vector3(px, Sample(x, z) * maxHeight, pz), normal, Vector3(1.0f, 1.0f, 1.0f),
                              static_cast<float>(x) / static_cast<float>(resolution - 1),
                              1.0f - static_cast<float>(z) / static_cast<float>(resolution - 1));
                vertices.push_back(vertex);
            }
        }

        indices.reserve(static_cast<size_t>((resolution - 1) * (resolution - 1) * 6));

        for (int z = 0; z < resolution - 1; ++z)
        {
            for (int x = 0; x < resolution - 1; ++x)
            {
                const unsigned int i0 = static_cast<unsigned int>(z * resolution + x);
                const unsigned int i1 = i0 + 1;
                const unsigned int i2 = i0 + static_cast<unsigned int>(resolution);
                const unsigned int i3 = i2 + 1;

                // Buraco: sem triangulos (nem colisao).
                if (!holes.empty() && holes[static_cast<size_t>(z * (resolution - 1) + x)] != 0)
                {
                    continue;
                }

                // Anti-horario visto de cima.
                indices.insert(indices.end(), { i0, i3, i1, i0, i2, i3 });
            }
        }

        mesh.SetVertices(vertices);
        mesh.SetIndices(indices);
    }

    std::string Terrain::EncodeHeights() const
    {
        std::vector<unsigned char> bytes;
        bytes.reserve(heights.size() * 2);

        for (float h : heights)
        {
            const std::uint16_t value = static_cast<std::uint16_t>(std::lround(std::clamp(h, 0.0f, 1.0f) * 65535.0f));
            bytes.push_back(static_cast<unsigned char>(value & 0xFF));
            bytes.push_back(static_cast<unsigned char>(value >> 8));
        }

        return EncodeBase64(bytes);
    }

    bool Terrain::DecodeHeights(const std::string& text)
    {
        const std::vector<unsigned char> bytes = DecodeBase64(text);

        if (bytes.size() != static_cast<size_t>(resolution * resolution) * 2)
        {
            return false;
        }

        heights.resize(static_cast<size_t>(resolution * resolution));

        for (size_t i = 0; i < heights.size(); ++i)
        {
            const std::uint16_t value = static_cast<std::uint16_t>(bytes[i * 2] | (bytes[i * 2 + 1] << 8));
            heights[i] = static_cast<float>(value) / 65535.0f;
        }

        return true;
    }

    std::string Terrain::EncodeSplat() const
    {
        const size_t points = static_cast<size_t>(resolution * resolution);

        if (splat.size() != points * MaxLayers)
        {
            return std::string();
        }

        // Ate 4 camadas: 4 canais (o arquivo fica menor e as versoes
        // antigas da engine continuam lendo).
        const size_t channels = layers.size() <= 4 ? 4 : MaxLayers;
        std::vector<unsigned char> bytes(points * channels);

        for (size_t i = 0; i < points; ++i)
        {
            std::copy_n(&splat[i * MaxLayers], channels, &bytes[i * channels]);
        }

        return EncodeBase64(bytes);
    }

    bool Terrain::DecodeSplat(const std::string& text)
    {
        const std::vector<unsigned char> bytes = DecodeBase64(text);
        const size_t points = static_cast<size_t>(resolution * resolution);
        size_t channels = 0;

        if (bytes.size() == points * 4) channels = 4;
        else if (bytes.size() == points * MaxLayers) channels = MaxLayers;
        else return false;

        splat.assign(points * MaxLayers, 0);

        for (size_t i = 0; i < points; ++i)
        {
            std::copy_n(&bytes[i * channels], channels, &splat[i * MaxLayers]);
        }

        TouchSplat();
        return true;
    }

    // ---------------------------------------------------------------
    // Folhagem
    // ---------------------------------------------------------------

    const char* Terrain::FoliageShapeName(FoliageShape shape)
    {
        switch (shape)
        {
        case FoliageShape::Grass:  return "Grama";
        case FoliageShape::Pine:   return "Pinheiro";
        case FoliageShape::Tree:   return "Arvore";
        case FoliageShape::Bush:   return "Arbusto";
        case FoliageShape::Rock:   return "Pedra";
        case FoliageShape::Flower: return "Flores";
        case FoliageShape::Model:  return "Modelo";
        }

        return "Folhagem";
    }

    void Terrain::TouchFoliage()
    {
        static unsigned int counter = 0;
        foliageVersion = ++counter;
    }

    int Terrain::AddFoliageType(FoliageShape shape, const std::string& model)
    {
        if (foliageTypes.size() >= 32)
        {
            return -1;
        }

        FoliageType type;
        type.shape = shape;
        type.model = model;
        type.name = FoliageShapeName(shape);

        // Valores que ja ficam bonitos para cada forma.
        switch (shape)
        {
        case FoliageShape::Grass:
            type.density = 6.0f; type.minScale = 0.7f; type.maxScale = 1.3f; type.alignToSlope = true;
            type.castShadows = false; type.drawDistance = 60.0f; type.maxSlope = 38.0f;
            break;
        case FoliageShape::Flower:
            type.density = 1.5f; type.minScale = 0.7f; type.maxScale = 1.2f; type.alignToSlope = true;
            type.castShadows = false; type.drawDistance = 50.0f; type.maxSlope = 30.0f;
            break;
        case FoliageShape::Pine:
            type.density = 0.04f; type.minScale = 0.7f; type.maxScale = 1.4f; type.collision = true;
            type.collisionRadius = 0.3f; type.collisionHeight = 4.0f; type.maxSlope = 35.0f; type.drawDistance = 250.0f;
            type.impostorDistance = 70.0f;
            break;
        case FoliageShape::Tree:
            type.density = 0.03f; type.minScale = 0.8f; type.maxScale = 1.3f; type.collision = true;
            type.collisionRadius = 0.35f; type.collisionHeight = 3.0f; type.maxSlope = 30.0f; type.drawDistance = 250.0f;
            type.impostorDistance = 70.0f;
            break;
        case FoliageShape::Bush:
            type.density = 0.3f; type.minScale = 0.6f; type.maxScale = 1.3f; type.maxSlope = 35.0f; type.drawDistance = 120.0f;
            type.impostorDistance = 45.0f;
            break;
        case FoliageShape::Rock:
            type.density = 0.1f; type.minScale = 0.4f; type.maxScale = 1.8f; type.alignToSlope = true; type.wind = false;
            type.maxSlope = 60.0f; type.drawDistance = 180.0f;
            break;
        case FoliageShape::Model:
            type.density = 0.05f; type.wind = false; type.drawDistance = 200.0f;
            break;
        }

        foliageTypes.push_back(type);
        TouchFoliage();
        return static_cast<int>(foliageTypes.size()) - 1;
    }

    void Terrain::RemoveFoliageType(int index)
    {
        if (index < 0 || index >= static_cast<int>(foliageTypes.size()))
        {
            return;
        }

        foliageTypes.erase(foliageTypes.begin() + index);
        std::vector<FoliageInstance> kept;
        kept.reserve(foliage.size());

        for (FoliageInstance instance : foliage)
        {
            if (instance.type == index) continue;
            if (instance.type > index) --instance.type;
            kept.push_back(instance);
        }

        foliage = std::move(kept);
        TouchFoliage();
    }

    bool Terrain::CanPlantAt(const FoliageType& type, float x, float z) const
    {
        if (!Contains(x, z) || IsHole(x, z))
        {
            return false;
        }

        const Vector3 normal = NormalAt(x, z);
        const float slope = std::acos(std::clamp(normal.y, -1.0f, 1.0f)) * 180.0f / 3.14159265f;
        return slope <= type.maxSlope;
    }

    int Terrain::PaintFoliage(int typeIndex, float x, float z, float radius, float amount, unsigned int seed)
    {
        if (typeIndex < 0 || typeIndex >= static_cast<int>(foliageTypes.size()) || radius <= 0.0f || amount <= 0.0f)
        {
            return 0;
        }

        const FoliageType& type = foliageTypes[static_cast<size_t>(typeIndex)];
        const float density = std::max(type.density, 0.0005f);
        const float spacing = 0.7f / std::sqrt(density);   // distancia minima entre duas do mesmo tipo
        const float area = 3.14159265f * radius * radius;

        // Quantas ja tem no circulo (e onde estao, para nao amontoar).
        std::vector<std::pair<float, float>> nearby;
        const float reach = radius + spacing;

        for (const FoliageInstance& instance : foliage)
        {
            if (instance.type != typeIndex) continue;
            const float dx = instance.x - x;
            const float dz = instance.z - z;
            if (dx * dx + dz * dz <= reach * reach) nearby.emplace_back(instance.x, instance.z);
        }

        const int target = static_cast<int>(std::lround(density * area));
        int inside = 0;

        for (const auto& p : nearby)
        {
            if ((p.first - x) * (p.first - x) + (p.second - z) * (p.second - z) <= radius * radius) ++inside;
        }

        const int wanted = std::max(0, target - inside);
        const int attempts = std::min(4000, std::max(wanted > 0 ? 1 : 0, static_cast<int>(std::ceil(wanted * std::clamp(amount, 0.0f, 1.0f)))) * 3);
        int added = 0;
        std::uint32_t state = seed * 747796405u + 2891336453u;

        auto random01 = [&state]()
        {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFFF) / 16777215.0f;
        };

        const int limit = static_cast<int>(std::ceil(wanted * std::clamp(amount, 0.0f, 1.0f)));

        for (int attempt = 0; attempt < attempts && added < limit; ++attempt)
        {
            const float angle = random01() * 6.2831853f;
            const float distance = std::sqrt(random01()) * radius;
            const float px = x + std::cos(angle) * distance;
            const float pz = z + std::sin(angle) * distance;

            if (!CanPlantAt(type, px, pz))
            {
                continue;
            }

            bool crowded = false;

            for (const auto& p : nearby)
            {
                if ((p.first - px) * (p.first - px) + (p.second - pz) * (p.second - pz) < spacing * spacing)
                {
                    crowded = true;
                    break;
                }
            }

            if (crowded)
            {
                continue;
            }

            FoliageInstance instance;
            instance.x = px;
            instance.z = pz;
            instance.rotation = random01() * 6.2831853f;
            instance.scale = type.minScale + (type.maxScale - type.minScale) * random01();
            instance.type = static_cast<std::uint8_t>(typeIndex);
            foliage.push_back(instance);
            nearby.emplace_back(px, pz);
            ++added;
        }

        if (added > 0)
        {
            TouchFoliage();
        }

        return added;
    }

    int Terrain::EraseFoliage(int typeIndex, float x, float z, float radius)
    {
        const size_t before = foliage.size();

        foliage.erase(std::remove_if(foliage.begin(), foliage.end(), [&](const FoliageInstance& instance)
        {
            const float dx = instance.x - x;
            const float dz = instance.z - z;
            return (typeIndex < 0 || instance.type == typeIndex) && dx * dx + dz * dz <= radius * radius;
        }), foliage.end());

        const int removed = static_cast<int>(before - foliage.size());

        if (removed > 0)
        {
            TouchFoliage();
        }

        return removed;
    }

    int Terrain::FillFoliage(int typeIndex, int onlyLayer, unsigned int seed)
    {
        if (typeIndex < 0 || typeIndex >= static_cast<int>(foliageTypes.size()))
        {
            return 0;
        }

        const FoliageType& type = foliageTypes[static_cast<size_t>(typeIndex)];
        ClearFoliage(typeIndex);

        // Grade com sorteio dentro de cada celula: espalha sem amontoar.
        const float density = std::max(type.density, 0.0005f);
        const float cell = 1.0f / std::sqrt(density);
        const float half = size * 0.5f;
        const int cells = std::min(2000, static_cast<int>(std::ceil(size / cell)));
        std::uint32_t state = seed * 2654435761u + 12345u;

        auto random01 = [&state]()
        {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFFF) / 16777215.0f;
        };

        int added = 0;

        for (int gz = 0; gz < cells && foliage.size() < 400000; ++gz)
        {
            for (int gx = 0; gx < cells; ++gx)
            {
                const float px = -half + (static_cast<float>(gx) + 0.15f + random01() * 0.7f) * cell;
                const float pz = -half + (static_cast<float>(gz) + 0.15f + random01() * 0.7f) * cell;
                const float rotation = random01() * 6.2831853f;
                const float scale = type.minScale + (type.maxScale - type.minScale) * random01();

                if (!CanPlantAt(type, px, pz))
                {
                    continue;
                }

                if (onlyLayer >= 0)
                {
                    float w[MaxLayers];
                    LayerWeights(px, pz, w);

                    // Na borda da camada fica mais ralo (transicao natural).
                    if (w[std::min(onlyLayer, MaxLayers - 1)] < 0.25f + random01() * 0.5f)
                    {
                        continue;
                    }
                }

                FoliageInstance instance;
                instance.x = px;
                instance.z = pz;
                instance.rotation = rotation;
                instance.scale = scale;
                instance.type = static_cast<std::uint8_t>(typeIndex);
                foliage.push_back(instance);
                ++added;
            }
        }

        TouchFoliage();
        return added;
    }

    void Terrain::ClearFoliage(int typeIndex)
    {
        if (typeIndex < 0)
        {
            foliage.clear();
        }
        else
        {
            foliage.erase(std::remove_if(foliage.begin(), foliage.end(),
                [typeIndex](const FoliageInstance& instance) { return instance.type == typeIndex; }), foliage.end());
        }

        TouchFoliage();
    }

    size_t Terrain::FoliageCount(int typeIndex) const
    {
        if (typeIndex < 0)
        {
            return foliage.size();
        }

        return static_cast<size_t>(std::count_if(foliage.begin(), foliage.end(),
            [typeIndex](const FoliageInstance& instance) { return instance.type == typeIndex; }));
    }

    std::string Terrain::EncodeFoliage() const
    {
        // 13 bytes por planta: x, z (float), giro e escala (16 bits), tipo.
        std::vector<unsigned char> bytes;
        bytes.reserve(foliage.size() * 13);

        auto putFloat = [&bytes](float value)
        {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &value, 4);
            for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<unsigned char>((bits >> (8 * i)) & 0xFF));
        };

        auto put16 = [&bytes](std::uint16_t value)
        {
            bytes.push_back(static_cast<unsigned char>(value & 0xFF));
            bytes.push_back(static_cast<unsigned char>(value >> 8));
        };

        for (const FoliageInstance& instance : foliage)
        {
            putFloat(instance.x);
            putFloat(instance.z);
            float rotation = std::fmod(instance.rotation, 6.2831853f);
            if (rotation < 0.0f) rotation += 6.2831853f;
            put16(static_cast<std::uint16_t>(std::lround(rotation / 6.2831853f * 65535.0f)));
            put16(static_cast<std::uint16_t>(std::lround(std::clamp(instance.scale, 0.0f, 20.0f) / 20.0f * 65535.0f)));
            bytes.push_back(instance.type);
        }

        return EncodeBase64(bytes);
    }

    bool Terrain::DecodeFoliage(const std::string& text)
    {
        const std::vector<unsigned char> bytes = DecodeBase64(text);

        if (bytes.size() % 13 != 0)
        {
            return false;
        }

        foliage.clear();
        foliage.reserve(bytes.size() / 13);

        for (size_t i = 0; i + 13 <= bytes.size(); i += 13)
        {
            auto getFloat = [&](size_t at)
            {
                std::uint32_t bits = 0;
                for (int k = 0; k < 4; ++k) bits |= static_cast<std::uint32_t>(bytes[at + static_cast<size_t>(k)]) << (8 * k);
                float value = 0.0f;
                std::memcpy(&value, &bits, 4);
                return value;
            };

            FoliageInstance instance;
            instance.x = getFloat(i);
            instance.z = getFloat(i + 4);
            instance.rotation = static_cast<float>(bytes[i + 8] | (bytes[i + 9] << 8)) / 65535.0f * 6.2831853f;
            instance.scale = static_cast<float>(bytes[i + 10] | (bytes[i + 11] << 8)) / 65535.0f * 20.0f;
            instance.type = bytes[i + 12];

            if (instance.type < foliageTypes.size())
            {
                foliage.push_back(instance);
            }
        }

        TouchFoliage();
        return true;
    }

    std::string Terrain::EncodeHoles() const
    {
        if (!HasHoles())
        {
            return std::string();
        }

        // Um bit por quadradinho.
        std::vector<unsigned char> bits((holes.size() + 7) / 8, 0);

        for (size_t i = 0; i < holes.size(); ++i)
        {
            if (holes[i]) bits[i / 8] |= static_cast<unsigned char>(1u << (i % 8));
        }

        return EncodeBase64(bits);
    }

    bool Terrain::DecodeHoles(const std::string& text)
    {
        const size_t cells = static_cast<size_t>((resolution - 1) * (resolution - 1));
        const std::vector<unsigned char> bits = DecodeBase64(text);

        if (bits.size() != (cells + 7) / 8)
        {
            return false;
        }

        holes.assign(cells, 0);

        for (size_t i = 0; i < cells; ++i)
        {
            holes[i] = (bits[i / 8] >> (i % 8)) & 1u;
        }

        return true;
    }
}
