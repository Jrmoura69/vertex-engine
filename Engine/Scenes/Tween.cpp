#include "Tween.h"

#include "GameObject.h"
#include "Scene.h"

#include <algorithm>

namespace Vertex
{
    namespace
    {
        GameObject* FindObject(Scene& scene, std::uint64_t id)
        {
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                GameObject* o = scene.GetGameObject(i);
                if (o && o->GetId() == id) return o;
            }
            return nullptr;
        }
    }

    float TweenGroup::Duration() const
    {
        float duration = 0.0f;
        for (const TweenStep& step : steps)
            if (step.kind != TweenStep::Kind::Call && !step.instant) duration = std::max(duration, step.duration);
        return duration;
    }

    Tween& TweenPlayer::Create()
    {
        tweens.push_back(std::make_unique<Tween>());
        tweens.back()->id = nextId++;
        return *tweens.back();
    }

    Tween* TweenPlayer::Find(int id)
    {
        for (auto& tween : tweens)
            if (tween->id == id && !tween->done) return tween.get();
        return nullptr;
    }

    void TweenPlayer::Stop(int id)
    {
        if (Tween* tween = Find(id)) tween->done = true;
    }

    void TweenPlayer::StopObject(std::uint64_t object)
    {
        for (auto& tween : tweens)
            for (const TweenGroup& group : tween->groups)
                for (const TweenStep& step : group.steps)
                    if (step.kind == TweenStep::Kind::Property && step.object == object) tween->done = true;
    }

    void TweenPlayer::Clear()
    {
        tweens.clear();
    }

    size_t TweenPlayer::ActiveCount() const
    {
        size_t count = 0;
        for (const auto& tween : tweens) if (!tween->done) ++count;
        return count;
    }

    bool TweenPlayer::Read(Scene& scene, TweenStep& step, Vector3& value)
    {
        if (step.kind == TweenStep::Kind::Custom) return step.get && step.get(value);
        if (step.kind != TweenStep::Kind::Property) return false;

        if (TimelineEval::IsCamera(step.property)) return TimelineEval::Read(scene, nullptr, step.property, value);
        GameObject* object = FindObject(scene, step.object);
        if (!object) return false;

        if (step.opacity)
        {
            value = Vector3(object->GetMaterial().GetSurface().opacity, 0.0f, 0.0f);
            return true;
        }

        return TimelineEval::Read(scene, object, step.property, value);
    }

    void TweenPlayer::Write(Scene& scene, TweenStep& step, const Vector3& value)
    {
        if (step.kind == TweenStep::Kind::Custom)
        {
            if (step.set) step.set(value);
            return;
        }

        if (TimelineEval::IsCamera(step.property))
        {
            TimelineEval::Write(scene, nullptr, step.property, value);
            return;
        }

        GameObject* object = FindObject(scene, step.object);
        if (!object) return;

        if (step.opacity)
        {
            MaterialSurface& surface = object->GetMaterial().GetSurface();
            surface.opacity = std::clamp(value.x, 0.0f, 1.0f);
            if (surface.opacity < 0.999f && surface.alphaMode == AlphaMode::Opaque) surface.alphaMode = AlphaMode::Blend;
            return;
        }

        TimelineEval::Write(scene, object, step.property, value);
    }

    void TweenPlayer::StartGroup(Scene& scene, Tween& tween, TweenGroup& group)
    {
        for (TweenStep& step : group.steps)
        {
            if (step.kind == TweenStep::Kind::Wait) continue;

            if (step.kind == TweenStep::Kind::Call)
            {
                if (!tween.reverse && step.call) step.call();
                continue;
            }

            Vector3 current;
            if (!Read(scene, step, current))
            {
                step.duration = 0.0f;      // alvo sumiu: passo vazio
                step.from = step.target = current;
                continue;
            }

            if (!step.hasOrigin)
            {
                step.origin = current;
                step.hasOrigin = true;
            }

            step.from = current;
            step.target = tween.reverse ? step.origin : (step.relative ? current + step.to : step.to);

            if (step.instant)
            {
                Write(scene, step, step.target);
                step.from = step.target;
            }
        }
    }

    void TweenPlayer::Advance(Scene& scene, Tween& tween, float dt)
    {
        int guard = 0;

        while (!tween.done && guard++ < 64)
        {
            if (tween.groups.empty())
            {
                tween.done = true;
                return;
            }

            TweenGroup& group = tween.groups[static_cast<size_t>(tween.group)];

            if (!tween.groupStarted)
            {
                tween.groupStarted = true;
                tween.time = 0.0f;
                StartGroup(scene, tween, group);
                if (tween.done) return;   // um "Depois" parou este movimento
            }

            const float duration = group.Duration();
            tween.time += dt;
            dt = 0.0f;

            for (TweenStep& step : group.steps)
            {
                if ((step.kind != TweenStep::Kind::Property && step.kind != TweenStep::Kind::Custom) || step.instant) continue;
                const float t = step.duration <= 0.0f ? 1.0f : std::min(tween.time / step.duration, 1.0f);
                const float k = Easing::Apply(step.ease, t);
                Write(scene, step, step.from + (step.target - step.from) * k);
            }

            if (tween.time < duration) return;

            // Grupo acabou: o tempo que sobrou vai para o proximo.
            dt = tween.time - duration;
            tween.groupStarted = false;
            const int last = static_cast<int>(tween.groups.size()) - 1;

            if (!tween.reverse && tween.group < last) { ++tween.group; continue; }
            if (tween.reverse && tween.group > 0) { --tween.group; continue; }

            // Fim de uma passada.
            if (tween.pingPong && !tween.reverse)
            {
                tween.reverse = true;
                tween.group = last;
                continue;
            }

            if (tween.loops != 0)
            {
                if (tween.loops > 0) --tween.loops;
                tween.reverse = false;
                tween.group = 0;
                if (duration <= 0.0f && dt <= 0.0f && guard > 32) return;   // sequencia sem tempo: espera o proximo frame
                continue;
            }

            tween.done = true;
        }
    }

    void TweenPlayer::Update(Scene& scene, float deltaTime, float unscaledDeltaTime)
    {
        // Passos "Depois" podem criar movimentos novos: so os que ja existiam andam agora.
        const size_t count = tweens.size();

        for (size_t i = 0; i < count && i < tweens.size(); ++i)
        {
            Tween& tween = *tweens[i];
            if (tween.done || tween.paused) continue;
            Advance(scene, tween, tween.unscaled ? unscaledDeltaTime : deltaTime);
        }

        tweens.erase(std::remove_if(tweens.begin(), tweens.end(), [](const std::unique_ptr<Tween>& t) { return t->done; }), tweens.end());
    }
}
