#include "Animation.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    // ---------------------------------------------------------------
    // Quaternion
    // ---------------------------------------------------------------
    Quaternion Quaternion::Normalized() const
    {
        const float length = std::sqrt(x * x + y * y + z * z + w * w);

        if (length < 1e-8f)
        {
            return Quaternion();
        }

        return Quaternion{ x / length, y / length, z / length, w / length };
    }

    Quaternion Quaternion::Slerp(const Quaternion& a, Quaternion b, float t)
    {
        float cosine = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;

        // Pega o caminho mais curto.
        if (cosine < 0.0f)
        {
            b = Quaternion{ -b.x, -b.y, -b.z, -b.w };
            cosine = -cosine;
        }

        float wa = 1.0f - t;
        float wb = t;

        // Angulos grandes: interpolacao esferica. Pequenos: linear basta.
        if (cosine < 0.9995f)
        {
            const float angle = std::acos(std::min(cosine, 1.0f));
            const float sine = std::sin(angle);

            wa = std::sin((1.0f - t) * angle) / sine;
            wb = std::sin(t * angle) / sine;
        }

        return Quaternion{
            a.x * wa + b.x * wb,
            a.y * wa + b.y * wb,
            a.z * wa + b.z * wb,
            a.w * wa + b.w * wb
        }.Normalized();
    }

    // ---------------------------------------------------------------
    // JointPose
    // ---------------------------------------------------------------
    Matrix4 JointPose::ToMatrix() const
    {
        const Quaternion q = rotation.Normalized();

        const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

        Matrix4 result = Matrix4::Identity();
        float* m = result.m;

        // Colunas (padrao OpenGL) = eixos girados * escala.
        m[0] = (1.0f - 2.0f * (yy + zz)) * scale.x;
        m[1] = (2.0f * (xy + wz)) * scale.x;
        m[2] = (2.0f * (xz - wy)) * scale.x;

        m[4] = (2.0f * (xy - wz)) * scale.y;
        m[5] = (1.0f - 2.0f * (xx + zz)) * scale.y;
        m[6] = (2.0f * (yz + wx)) * scale.y;

        m[8] = (2.0f * (xz + wy)) * scale.z;
        m[9] = (2.0f * (yz - wx)) * scale.z;
        m[10] = (1.0f - 2.0f * (xx + yy)) * scale.z;

        m[12] = translation.x;
        m[13] = translation.y;
        m[14] = translation.z;

        return result;
    }

    JointPose JointPose::Lerp(const JointPose& a, const JointPose& b, float t)
    {
        JointPose result;
        result.translation = a.translation + (b.translation - a.translation) * t;
        result.rotation = Quaternion::Slerp(a.rotation, b.rotation, t);
        result.scale = a.scale + (b.scale - a.scale) * t;
        return result;
    }

    // ---------------------------------------------------------------
    // Skeleton / AnimationSet
    // ---------------------------------------------------------------
    int Skeleton::Find(const std::string& name) const
    {
        for (size_t i = 0; i < joints.size(); ++i)
        {
            if (joints[i].name == name)
            {
                return static_cast<int>(i);
            }
        }

        return -1;
    }

    int AnimationSet::FindClip(const std::string& name) const
    {
        for (size_t i = 0; i < clips.size(); ++i)
        {
            if (clips[i].name == name)
            {
                return static_cast<int>(i);
            }
        }

        return -1;
    }

    // ---------------------------------------------------------------
    // AnimationClip
    // ---------------------------------------------------------------
    void AnimationClip::Sample(float sampleTime, std::vector<JointPose>& pose) const
    {
        for (const Channel& channel : channels)
        {
            if (channel.times.empty() || channel.joint < 0 || channel.joint >= static_cast<int>(pose.size()))
            {
                continue;
            }

            const size_t stride = channel.path == Path::Rotation ? 4 : 3;
            const size_t keys = channel.times.size();

            if (channel.values.size() < keys * stride)
            {
                continue;
            }

            // Acha o par de quadros em volta do tempo pedido.
            size_t next = static_cast<size_t>(
                std::upper_bound(channel.times.begin(), channel.times.end(), sampleTime) - channel.times.begin());

            size_t first = next == 0 ? 0 : next - 1;
            next = std::min(next, keys - 1);

            float t = 0.0f;

            if (next != first && !channel.step)
            {
                const float span = channel.times[next] - channel.times[first];
                t = span > 0.0f ? std::clamp((sampleTime - channel.times[first]) / span, 0.0f, 1.0f) : 0.0f;
            }

            const float* a = &channel.values[first * stride];
            const float* b = &channel.values[next * stride];
            JointPose& target = pose[static_cast<size_t>(channel.joint)];

            if (channel.path == Path::Rotation)
            {
                target.rotation = Quaternion::Slerp(
                    Quaternion{ a[0], a[1], a[2], a[3] },
                    Quaternion{ b[0], b[1], b[2], b[3] }, t);
            }
            else
            {
                const Vector3 va(a[0], a[1], a[2]);
                const Vector3 vb(b[0], b[1], b[2]);
                const Vector3 value = va + (vb - va) * t;

                if (channel.path == Path::Translation) target.translation = value;
                else target.scale = value;
            }
        }
    }

    // ---------------------------------------------------------------
    // Animator
    // ---------------------------------------------------------------
    void Animator::SetData(std::shared_ptr<const AnimationSet> newData, const std::string& path)
    {
        data = std::move(newData);
        modelPath = path;

        if (data && defaultClip.empty() && !data->clips.empty())
        {
            defaultClip = data->clips.front().name;
        }

        Reset();
    }

    bool Animator::HasData() const
    {
        return data != nullptr;
    }

    const AnimationSet* Animator::GetData() const
    {
        return data.get();
    }

    const std::string& Animator::GetModelPath() const
    {
        return modelPath;
    }

    bool Animator::Play(const std::string& name, float fade, PlayMode mode)
    {
        started = true;

        if (!data)
        {
            return false;
        }

        const int index = data->FindClip(name);

        if (index < 0)
        {
            return false;
        }

        if (index == current)
        {
            // Mesma animacao: so troca o jeito de tocar (uma vez recomeca se ja acabou).
            if (!Loops(mode) && IsFinished()) time = 0.0f;
            currentMode = mode;
            return true;
        }

        previous = current;
        previousTime = time;
        previousMode = currentMode;
        previousBlend = blend;
        previousBlendWeight = blendWeight;
        fadeDuration = std::max(fade, 0.0f);
        fadeElapsed = 0.0f;

        current = index;
        currentMode = mode;
        time = 0.0f;
        blend = -1;
        blendWeight = 0.0f;

        return true;
    }

    void Animator::SetBlend(const std::string& name, float weight)
    {
        const int index = (data && !name.empty()) ? data->FindClip(name) : -1;

        if (index < 0 || index == current)
        {
            blend = -1;
            blendWeight = 0.0f;
            return;
        }

        blend = index;
        blendWeight = std::clamp(weight, 0.0f, 1.0f);
    }

    std::string Animator::GetBlendName() const
    {
        return (data && blend >= 0) ? data->clips[static_cast<size_t>(blend)].name : std::string();
    }

    float Animator::GetBlendWeight() const
    {
        return blend >= 0 ? blendWeight : 0.0f;
    }

    bool Animator::IsFinished() const
    {
        if (!data || current < 0 || Loops(currentMode)) return false;
        return time >= data->clips[static_cast<size_t>(current)].duration - 1e-4f;
    }

    void Animator::Stop(float fade)
    {
        started = true;

        if (current < 0)
        {
            return;
        }

        previous = current;
        previousTime = time;
        previousMode = currentMode;
        previousBlend = blend;
        previousBlendWeight = blendWeight;
        fadeDuration = std::max(fade, 0.0f);
        fadeElapsed = 0.0f;

        current = -1;
        time = 0.0f;
        blend = -1;
        blendWeight = 0.0f;
    }

    std::string Animator::GetCurrentName() const
    {
        if (!data || current < 0 || current >= static_cast<int>(data->clips.size()))
        {
            return std::string();
        }

        return data->clips[static_cast<size_t>(current)].name;
    }

    float Animator::GetTime() const
    {
        return time;
    }

    bool Animator::IsPlaying() const
    {
        return current >= 0;
    }

    void Animator::Reset()
    {
        current = -1;
        previous = -1;
        time = 0.0f;
        previousTime = 0.0f;
        fadeDuration = 0.0f;
        fadeElapsed = 0.0f;
        started = false;
        currentMode = PlayMode::Default;
        previousMode = PlayMode::Default;
        blend = -1;
        blendWeight = 0.0f;
        previousBlend = -1;
        previousBlendWeight = 0.0f;
        rate = 1.0f;
        bones.clear();
        model.clear();
    }

    const std::vector<Matrix4>& Animator::GetBoneMatrices() const
    {
        return bones;
    }

    const std::vector<Matrix4>& Animator::GetModelMatrices() const
    {
        return model;
    }

    std::vector<Matrix4>& Animator::EditModelMatrices()
    {
        return model;
    }

    void Animator::RebuildBones()
    {
        if (!data || model.size() != data->skeleton.joints.size()) return;

        bones.resize(model.size());
        for (size_t i = 0; i < model.size(); ++i)
        {
            bones[i] = model[i] * data->skeleton.joints[i].inverseRest;
        }
    }

    void Animator::Update(float deltaTime)
    {
        if (!data || data->skeleton.joints.empty())
        {
            return;
        }

        if (!started)
        {
            started = true;

            if (playOnStart && !defaultClip.empty())
            {
                Play(defaultClip, 0.0f);
            }
        }

        const float step = deltaTime * speed * rate;
        const std::vector<AnimationClip>& clips = data->clips;

        auto duration = [&clips](int clip) { return clips[static_cast<size_t>(clip)].duration; };

        // Com mistura, o ciclo dura entre os dois (os passos ficam juntos).
        auto cycleScale = [&](int clip, int partner, float weight)
        {
            if (partner < 0 || weight <= 0.0f) return 1.0f;
            const float a = duration(clip);
            const float b = duration(partner);
            const float cycle = a + (b - a) * weight;
            return cycle > 1e-5f ? a / cycle : 1.0f;
        };

        // Avanca o tempo (com repeticao ou parando no fim).
        auto advance = [&](int clip, float& clipTime, float amount, bool repeat)
        {
            if (clip < 0)
            {
                return;
            }

            const float length = duration(clip);
            clipTime += amount;

            if (length <= 0.0f)
            {
                clipTime = 0.0f;
            }
            else if (repeat)
            {
                clipTime = std::fmod(clipTime, length);

                if (clipTime < 0.0f)
                {
                    clipTime += length;
                }
            }
            else
            {
                clipTime = std::clamp(clipTime, 0.0f, length);
            }
        };

        // Amostra uma animacao (com a segunda misturada) sobre a pose de descanso.
        const Skeleton& skeleton = data->skeleton;

        auto sample = [&](int clip, float clipTime, int partner, float weight, std::vector<JointPose>& out)
        {
            out.resize(skeleton.joints.size());
            for (size_t i = 0; i < out.size(); ++i) out[i] = skeleton.joints[i].rest;
            if (clip < 0) return;

            clips[static_cast<size_t>(clip)].Sample(clipTime, out);

            if (partner >= 0 && weight > 0.0f)
            {
                std::vector<JointPose> second(skeleton.joints.size());
                for (size_t i = 0; i < second.size(); ++i) second[i] = skeleton.joints[i].rest;

                const float a = duration(clip);
                const float phase = a > 0.0f ? clipTime / a : 0.0f;
                clips[static_cast<size_t>(partner)].Sample(phase * duration(partner), second);

                for (size_t i = 0; i < out.size(); ++i) out[i] = JointPose::Lerp(out[i], second[i], weight);
            }
        };

        advance(current, time, current >= 0 ? step * cycleScale(current, blend, blendWeight) : 0.0f, Loops(currentMode));

        const bool fading = fadeElapsed < fadeDuration;

        if (fading)
        {
            advance(previous, previousTime, previous >= 0 ? step * cycleScale(previous, previousBlend, previousBlendWeight) : 0.0f, Loops(previousMode));
            fadeElapsed += std::fabs(deltaTime);
        }

        // Pose atual.
        std::vector<JointPose> pose;
        sample(current, time, blend, blendWeight, pose);

        // Mistura com a anterior durante a troca.
        if (fading && fadeDuration > 0.0f)
        {
            std::vector<JointPose> old;
            sample(previous, previousTime, previousBlend, previousBlendWeight, old);

            // Suaviza o comeco e o fim da troca.
            float t = std::clamp(fadeElapsed / fadeDuration, 0.0f, 1.0f);
            t = t * t * (3.0f - 2.0f * t);

            for (size_t i = 0; i < pose.size(); ++i)
            {
                pose[i] = JointPose::Lerp(old[i], pose[i], t);
            }
        }

        BuildMatrices(pose);
    }

    void Animator::BuildMatrices(const std::vector<JointPose>& pose)
    {
        const Skeleton& skeleton = data->skeleton;
        const size_t count = skeleton.joints.size();

        model.resize(count);
        bones.resize(count);

        for (size_t i = 0; i < count; ++i)
        {
            const Skeleton::Joint& joint = skeleton.joints[i];
            const Matrix4 local = pose[i].ToMatrix();

            model[i] = joint.parent >= 0
                ? model[static_cast<size_t>(joint.parent)] * local
                : joint.base * local;

            // Vertice (salvo na pose de descanso) -> pose atual.
            bones[i] = model[i] * joint.inverseRest;
        }
    }
}
