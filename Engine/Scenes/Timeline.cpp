#include "Timeline.h"

#include "GameObject.h"
#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace Vertex
{
    namespace
    {
        constexpr float DegToRad = 3.14159265358979f / 180.0f;

        GameObject* FindDescendant(Scene& scene, GameObject& owner, const std::string& name)
        {
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                GameObject* o = scene.GetGameObject(i);
                if (!o || o == &owner || name != o->GetName()) continue;
                for (GameObject* p = o->GetParent(); p; p = p->GetParent())
                    if (p == &owner) return o;
            }
            return nullptr;
        }
    }

    void TimelineTrack::Sort()
    {
        std::stable_sort(keys.begin(), keys.end(), [](const TimelineKey& a, const TimelineKey& b) { return a.time < b.time; });
    }

    int TimelineTrack::SetKey(float time, const Vector3& value, const std::string& text, Ease ease)
    {
        time = std::max(time, 0.0f);

        for (size_t i = 0; i < keys.size(); ++i)
        {
            if (std::fabs(keys[i].time - time) < 0.001f)
            {
                keys[i].value = value;
                if (!text.empty()) keys[i].text = text;
                return static_cast<int>(i);
            }
        }

        TimelineKey key;
        key.time = time;
        key.value = value;
        key.text = text;
        key.ease = ease;
        keys.push_back(key);
        Sort();

        for (size_t i = 0; i < keys.size(); ++i)
            if (std::fabs(keys[i].time - time) < 0.0005f) return static_cast<int>(i);
        return 0;
    }

    TimelineTrack* Timeline::FindTrack(const std::string& target, TimelineProperty property)
    {
        for (TimelineTrack& track : tracks)
            if (track.target == target && track.property == property) return &track;
        return nullptr;
    }

    TimelineTrack& Timeline::GetOrAddTrack(const std::string& target, TimelineProperty property)
    {
        if (TimelineTrack* found = FindTrack(target, property)) return *found;
        TimelineTrack track;
        track.target = target;
        track.property = property;
        tracks.push_back(track);
        return tracks.back();
    }

    namespace TimelineEval
    {
        const char* PropertyName(TimelineProperty property)
        {
            static const char* names[] = { "Posição", "Rotação", "Escala", "Ligado", "Cor", "Força da luz", "Cor da luz",
                                           "Câmera: posição", "Câmera: rotação", "Câmera: zoom (FOV)", "Som", "Evento" };
            const int i = static_cast<int>(property);
            return i >= 0 && i < static_cast<int>(TimelineProperty::Count) ? names[i] : "?";
        }

        const char* PropertyId(TimelineProperty property)
        {
            static const char* ids[] = { "position", "rotation", "scale", "active", "color", "lightIntensity", "lightColor",
                                         "cameraPosition", "cameraRotation", "cameraFov", "sound", "event" };
            const int i = static_cast<int>(property);
            return i >= 0 && i < static_cast<int>(TimelineProperty::Count) ? ids[i] : "position";
        }

        bool PropertyFromId(const std::string& id, TimelineProperty& out)
        {
            for (int i = 0; i < static_cast<int>(TimelineProperty::Count); ++i)
            {
                if (id == PropertyId(static_cast<TimelineProperty>(i)))
                {
                    out = static_cast<TimelineProperty>(i);
                    return true;
                }
            }
            return false;
        }

        TimelineValueKind Kind(TimelineProperty property)
        {
            switch (property)
            {
            case TimelineProperty::Active: return TimelineValueKind::Toggle;
            case TimelineProperty::Color:
            case TimelineProperty::LightColor: return TimelineValueKind::Color;
            case TimelineProperty::LightIntensity:
            case TimelineProperty::CameraFov: return TimelineValueKind::Number;
            case TimelineProperty::Sound:
            case TimelineProperty::Event: return TimelineValueKind::Trigger;
            default: return TimelineValueKind::Vector;
            }
        }

        bool IsCamera(TimelineProperty property)
        {
            return property == TimelineProperty::CameraPosition || property == TimelineProperty::CameraRotation ||
                   property == TimelineProperty::CameraFov;
        }

        GameObject* ResolveTarget(Scene& scene, GameObject& owner, const std::string& target)
        {
            if (target.empty()) return &owner;
            if (GameObject* child = FindDescendant(scene, owner, target)) return child;
            return scene.FindGameObject(target.c_str());
        }

        bool Sample(const TimelineTrack& track, float time, Vector3& out)
        {
            const std::vector<TimelineKey>& keys = track.keys;
            if (keys.empty()) return false;
            if (time <= keys.front().time) { out = keys.front().value; return true; }
            if (time >= keys.back().time) { out = keys.back().value; return true; }

            // Primeiro quadro depois da hora.
            const auto next = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const TimelineKey& k) { return t < k.time; });
            const TimelineKey& b = *next;
            const TimelineKey& a = *(next - 1);
            const float span = b.time - a.time;

            if (Kind(track.property) == TimelineValueKind::Toggle || span <= 0.0f)
            {
                out = a.value;
                return true;
            }

            const float t = Easing::Apply(a.ease, (time - a.time) / span);
            out = a.value + (b.value - a.value) * t;
            return true;
        }

        bool Read(Scene& scene, GameObject* target, TimelineProperty property, Vector3& out)
        {
            if (IsCamera(property))
            {
                const Camera& camera = scene.GetCamera();
                if (property == TimelineProperty::CameraPosition) out = camera.GetPosition();
                else if (property == TimelineProperty::CameraRotation) out = camera.GetRotation() * (1.0f / DegToRad);
                else out = Vector3(camera.GetFOV(), 0.0f, 0.0f);
                return true;
            }

            if (!target) return false;

            switch (property)
            {
            case TimelineProperty::Position: out = target->GetTransform().position; return true;
            case TimelineProperty::Rotation: out = target->GetTransform().rotation * (1.0f / DegToRad); return true;
            case TimelineProperty::Scale: out = target->GetTransform().scale; return true;
            case TimelineProperty::Active: out = Vector3(target->IsActive() ? 1.0f : 0.0f, 0.0f, 0.0f); return true;
            case TimelineProperty::Color: out = target->GetMaterial().GetBaseColor(); return true;
            case TimelineProperty::LightIntensity:
                if (!target->HasLight()) return false;
                out = Vector3(target->GetLight().intensity, 0.0f, 0.0f);
                return true;
            case TimelineProperty::LightColor:
                if (!target->HasLight()) return false;
                out = target->GetLight().color;
                return true;
            default: return false;
            }
        }

        void Write(Scene& scene, GameObject* target, TimelineProperty property, const Vector3& value)
        {
            if (IsCamera(property))
            {
                Camera& camera = scene.GetCamera();
                if (property == TimelineProperty::CameraPosition) camera.SetPosition(value);
                else if (property == TimelineProperty::CameraRotation) camera.SetRotation(value * DegToRad);
                else camera.SetFOV(std::clamp(value.x, 5.0f, 150.0f));
                return;
            }

            if (!target) return;

            switch (property)
            {
            case TimelineProperty::Position: target->GetTransform().position = value; break;
            case TimelineProperty::Rotation: target->GetTransform().rotation = value * DegToRad; break;
            case TimelineProperty::Scale: target->GetTransform().scale = value; break;
            case TimelineProperty::Active:
            {
                const bool on = value.x > 0.5f;
                if (target->IsActive() != on) target->SetActive(on);
                break;
            }
            case TimelineProperty::Color:
                target->GetMaterial().SetBaseColor(Vector3(std::clamp(value.x, 0.0f, 1.0f), std::clamp(value.y, 0.0f, 1.0f), std::clamp(value.z, 0.0f, 1.0f)));
                break;
            case TimelineProperty::LightIntensity:
                if (target->HasLight()) target->GetLight().intensity = std::max(value.x, 0.0f);
                break;
            case TimelineProperty::LightColor:
                if (target->HasLight()) target->GetLight().color = value;
                break;
            default: break;
            }
        }

        void Apply(Scene& scene, GameObject& owner, const Timeline& timeline, float time)
        {
            for (const TimelineTrack& track : timeline.tracks)
            {
                if (!track.enabled || Kind(track.property) == TimelineValueKind::Trigger) continue;
                Vector3 value;
                if (!Sample(track, time, value)) continue;
                GameObject* target = IsCamera(track.property) ? nullptr : ResolveTarget(scene, owner, track.target);
                if (!IsCamera(track.property) && !target) continue;
                Write(scene, target, track.property, value);
            }
        }

        void Triggers(const Timeline& timeline, float from, float to, std::vector<Trigger>& out)
        {
            for (const TimelineTrack& track : timeline.tracks)
            {
                if (!track.enabled || Kind(track.property) != TimelineValueKind::Trigger) continue;
                for (const TimelineKey& key : track.keys)
                    if (key.time > from && key.time <= to) out.push_back({ &track, &key });
            }

            std::stable_sort(out.begin(), out.end(), [](const Trigger& a, const Trigger& b) { return a.key->time < b.key->time; });
        }
    }
}
