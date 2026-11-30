#include "Particles.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    namespace
    {
        constexpr float Pi = 3.14159265358979f;
        constexpr int HardLimit = 20000;
    }

    ParticleSettings ParticleEmitter::Preset(const std::string& name)
    {
        ParticleSettings s;

        if (name == "fogo")
        {
            s.rate = 60.0f;
            s.lifetimeMin = 0.5f; s.lifetimeMax = 1.0f;
            s.speedMin = 0.8f; s.speedMax = 1.6f;
            s.spread = 12.0f; s.emitRadius = 0.2f;
            s.gravity = Vector3(0.0f, 1.2f, 0.0f);
            s.startSize = 0.55f; s.endSize = 0.1f;
            s.startColor = Vector3(1.0f, 0.75f, 0.3f);
            s.endColor = Vector3(0.9f, 0.15f, 0.02f);
            s.startAlpha = 0.9f; s.endAlpha = 0.0f;
            s.brightness = 3.0f;
            s.spin = 90.0f;
            s.blend = ParticleBlend::Additive;
        }
        else if (name == "fumaca")
        {
            s.rate = 12.0f;
            s.lifetimeMin = 2.5f; s.lifetimeMax = 4.0f;
            s.speedMin = 0.4f; s.speedMax = 0.8f;
            s.spread = 15.0f; s.emitRadius = 0.25f;
            s.gravity = Vector3(0.15f, 0.3f, 0.0f);
            s.drag = 0.3f;
            s.startSize = 0.5f; s.endSize = 2.0f;
            s.startColor = Vector3(0.12f, 0.12f, 0.13f);
            s.endColor = Vector3(0.3f, 0.3f, 0.32f);
            s.startAlpha = 0.5f; s.endAlpha = 0.0f;
            s.spin = 30.0f;
            s.blend = ParticleBlend::Alpha;
        }
        else if (name == "faiscas")
        {
            s.rate = 40.0f;
            s.lifetimeMin = 0.4f; s.lifetimeMax = 0.9f;
            s.speedMin = 3.0f; s.speedMax = 6.0f;
            s.spread = 45.0f; s.emitRadius = 0.05f;
            s.gravity = Vector3(0.0f, -9.81f, 0.0f);
            s.startSize = 0.06f; s.endSize = 0.02f;
            s.startColor = Vector3(1.0f, 0.85f, 0.4f);
            s.endColor = Vector3(1.0f, 0.4f, 0.05f);
            s.startAlpha = 1.0f; s.endAlpha = 0.6f;
            s.brightness = 6.0f;
            s.stretch = 0.05f;
            s.blend = ParticleBlend::Additive;
        }
        else if (name == "chuva")
        {
            s.rate = 600.0f;
            s.maxParticles = 3000;
            s.lifetimeMin = 1.0f; s.lifetimeMax = 1.2f;
            s.speedMin = 12.0f; s.speedMax = 14.0f;
            s.direction = Vector3(0.05f, -1.0f, 0.0f);
            s.spread = 2.0f; s.emitRadius = 10.0f;
            s.startSize = 0.025f; s.endSize = 0.025f;
            s.startColor = Vector3(0.7f, 0.78f, 0.9f);
            s.endColor = s.startColor;
            s.startAlpha = 0.45f; s.endAlpha = 0.45f;
            s.stretch = 0.035f;
            s.blend = ParticleBlend::Alpha;
        }
        else if (name == "explosao")
        {
            s.loop = false;
            s.duration = 0.1f;
            s.rate = 0.0f;
            s.burst = 120;
            s.lifetimeMin = 0.4f; s.lifetimeMax = 1.0f;
            s.speedMin = 3.0f; s.speedMax = 8.0f;
            s.spread = 180.0f; s.emitRadius = 0.2f;
            s.gravity = Vector3(0.0f, -2.0f, 0.0f);
            s.drag = 2.0f;
            s.startSize = 0.6f; s.endSize = 1.2f;
            s.startColor = Vector3(1.0f, 0.8f, 0.4f);
            s.endColor = Vector3(0.6f, 0.1f, 0.02f);
            s.startAlpha = 1.0f; s.endAlpha = 0.0f;
            s.brightness = 4.0f;
            s.spin = 120.0f;
            s.blend = ParticleBlend::Additive;
        }
        else if (name == "magia")
        {
            s.rate = 35.0f;
            s.lifetimeMin = 1.0f; s.lifetimeMax = 1.8f;
            s.speedMin = 0.2f; s.speedMax = 0.6f;
            s.spread = 180.0f; s.emitRadius = 0.5f;
            s.gravity = Vector3(0.0f, 0.6f, 0.0f);
            s.startSize = 0.12f; s.endSize = 0.0f;
            s.startColor = Vector3(0.5f, 0.7f, 1.0f);
            s.endColor = Vector3(0.9f, 0.4f, 1.0f);
            s.startAlpha = 1.0f; s.endAlpha = 0.0f;
            s.brightness = 4.0f;
            s.blend = ParticleBlend::Additive;
        }

        return s;
    }

    const std::vector<std::string>& ParticleEmitter::PresetNames()
    {
        static const std::vector<std::string> names = { "fogo", "fumaca", "faiscas", "chuva", "explosao", "magia" };
        return names;
    }

    float ParticleEmitter::Random()
    {
        // xorshift: rapido e o mesmo resultado em qualquer PC.
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return static_cast<float>(seed & 0xFFFFFFu) / static_cast<float>(0x1000000u);
    }

    float ParticleEmitter::Random(float a, float b)
    {
        return a + (b - a) * Random();
    }

    void ParticleEmitter::Play()
    {
        started = true;
        playing = true;
        playTime = 0.0f;
        spawnAccumulator = 0.0f;
        pendingBurst = std::max(settings.burst, 0);
    }

    void ParticleEmitter::Stop()
    {
        started = true;
        playing = false;
    }

    void ParticleEmitter::Clear()
    {
        particles.clear();
    }

    void ParticleEmitter::Reset()
    {
        particles.clear();
        started = false;
        playing = false;
        playTime = 0.0f;
        spawnAccumulator = 0.0f;
        pendingBurst = 0;
    }

    bool ParticleEmitter::IsPlaying() const
    {
        return playing;
    }

    const std::vector<Particle>& ParticleEmitter::GetParticles() const
    {
        return particles;
    }

    size_t ParticleEmitter::GetCount() const
    {
        return particles.size();
    }

    void ParticleEmitter::Emit(int count)
    {
        for (int i = 0; i < count; ++i)
        {
            Spawn(lastWorld);
        }
    }

    void ParticleEmitter::Spawn(const Matrix4& world)
    {
        const int limit = std::clamp(settings.maxParticles, 1, HardLimit);

        if (static_cast<int>(particles.size()) >= limit)
        {
            return;
        }

        Particle p;

        // Ponto dentro da esfera de nascimento.
        Vector3 offset;

        do
        {
            offset = Vector3(Random(-1.0f, 1.0f), Random(-1.0f, 1.0f), Random(-1.0f, 1.0f));
        }
        while (offset.LengthSquared() > 1.0f);

        offset = offset * settings.emitRadius;

        // Direcao dentro do cone em volta de 'direction'.
        Vector3 axis = settings.direction.LengthSquared() > 1e-8f ? settings.direction.Normalized() : Vector3(0.0f, 1.0f, 0.0f);
        const float spread = std::clamp(settings.spread, 0.0f, 180.0f) * Pi / 180.0f;
        const float cosMax = std::cos(spread);
        const float cosTheta = 1.0f - Random() * (1.0f - cosMax);
        const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
        const float phi = Random() * 2.0f * Pi;

        const Vector3 helper = std::fabs(axis.y) < 0.99f ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
        const Vector3 side = axis.Cross(helper).Normalized();
        const Vector3 up = side.Cross(axis);

        Vector3 dir = axis * cosTheta + side * (sinTheta * std::cos(phi)) + up * (sinTheta * std::sin(phi));

        const float speed = Random(settings.speedMin, settings.speedMax);

        if (settings.worldSpace)
        {
            p.position = world.TransformPoint(offset);
            dir = world.TransformDirection(dir);
            dir = dir.LengthSquared() > 1e-8f ? dir.Normalized() : axis;
        }
        else
        {
            p.position = offset;
        }

        p.velocity = dir * speed;
        p.lifetime = std::max(Random(settings.lifetimeMin, settings.lifetimeMax), 0.01f);
        p.rotation = Random() * 360.0f;
        p.spin = Random(-settings.spin, settings.spin);
        p.sizeScale = Random(0.8f, 1.2f);

        particles.push_back(p);
    }

    void ParticleEmitter::Update(float deltaTime, const Matrix4& world)
    {
        lastWorld = world;

        if (!started)
        {
            started = true;

            if (settings.playOnStart)
            {
                Play();
            }
        }

        if (deltaTime <= 0.0f)
        {
            return;
        }

        // Nascimentos.
        if (playing)
        {
            for (; pendingBurst > 0; --pendingBurst)
            {
                Spawn(world);
            }

            spawnAccumulator += std::max(settings.rate, 0.0f) * deltaTime;

            // Nunca mais que um segundo de atraso de uma vez (janela travou).
            spawnAccumulator = std::min(spawnAccumulator, std::max(settings.rate, 1.0f));

            while (spawnAccumulator >= 1.0f)
            {
                spawnAccumulator -= 1.0f;
                Spawn(world);
            }

            playTime += deltaTime;

            if (!settings.loop && playTime >= settings.duration)
            {
                playing = false;
            }
        }

        // Movimento e morte.
        const float drag = std::max(settings.drag, 0.0f);

        for (Particle& p : particles)
        {
            p.age += deltaTime;
            p.velocity += settings.gravity * deltaTime;

            if (drag > 0.0f)
            {
                p.velocity *= 1.0f / (1.0f + drag * deltaTime);
            }

            p.position += p.velocity * deltaTime;
            p.rotation += p.spin * deltaTime;
        }

        particles.erase(
            std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.age >= p.lifetime; }),
            particles.end());
    }
}
