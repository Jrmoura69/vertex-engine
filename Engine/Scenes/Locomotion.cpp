#include "Locomotion.h"

#include "GameObject.h"
#include "Scene.h"
#include "../Animation/Humanoid.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    namespace Locomotion
    {
        namespace
        {
            constexpr float DegToRad = 3.14159265f / 180.0f;

            float Approach(float value, float target, float rate, float deltaTime)
            {
                const float step = rate * deltaTime;
                if (value < target) return std::min(value + step, target);
                return std::max(value - step, target);
            }

            bool Moves(const GameObject& object)
            {
                return object.HasCollider() && object.GetBody().type != BodyType::Static;
            }

            int Index(MoveState state) { return static_cast<int>(state); }

            // Animacao de um estado (com substituta se o modelo nao tiver).
            std::string ClipFor(const LocomotionSettings& s, const AnimationSet& data, MoveState state)
            {
                auto has = [&](MoveState st) -> const std::string*
                {
                    const std::string& c = s.clips[Index(st)];
                    return (!c.empty() && data.FindClip(c) >= 0) ? &c : nullptr;
                };

                MoveState order[2] = { state, state };
                switch (state)
                {
                case MoveState::Walk: order[1] = MoveState::Run; break;
                case MoveState::Run: order[1] = MoveState::Walk; break;
                case MoveState::Jump: order[1] = MoveState::Fall; break;
                case MoveState::Fall: order[1] = MoveState::Jump; break;
                case MoveState::Land: order[1] = MoveState::Idle; break;
                default: break;
                }

                for (MoveState st : order)
                {
                    if (const std::string* c = has(st)) return *c;
                }
                return std::string();
            }

            bool HasClip(const LocomotionSettings& s, const AnimationSet& data, MoveState state)
            {
                const std::string& c = s.clips[Index(state)];
                return !c.empty() && data.FindClip(c) >= 0;
            }

            float ClipDuration(const AnimationSet& data, const std::string& name)
            {
                const int i = data.FindClip(name);
                return i >= 0 ? data.clips[static_cast<size_t>(i)].duration : 0.0f;
            }

            GameObject* FindById(Scene& scene, std::uint64_t id)
            {
                for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                {
                    GameObject* o = scene.GetGameObject(i);
                    if (o && o->GetId() == id) return o;
                }
                return nullptr;
            }

            // Onde olhar num objeto: a cabeca, se ele (ou um filho) for um boneco.
            Vector3 LookPointOf(Scene& scene, GameObject& target)
            {
                GameObject* animated = target.HasAnimator() ? &target : nullptr;

                if (!animated)
                {
                    for (size_t i = 0; i < scene.GetGameObjectCount() && !animated; ++i)
                    {
                        GameObject* o = scene.GetGameObject(i);
                        if (!o || !o->HasAnimator()) continue;
                        for (const GameObject* p = o->GetParent(); p; p = p->GetParent())
                        {
                            if (p == &target) { animated = o; break; }
                        }
                    }
                }

                if (animated && animated->GetAnimator().GetData())
                {
                    const HumanoidMap& map = Bones(*animated);
                    const std::vector<Matrix4>& model = animated->GetAnimator().GetModelMatrices();
                    const int head = map.Get(HumanBone::Head);

                    if (head >= 0 && head < static_cast<int>(model.size()))
                    {
                        return animated->GetWorldMatrix().TransformPoint(PoseIK::JointPosition(model, head));
                    }
                }

                return target.GetWorldPosition();
            }
        }

        GameObject* FindMover(GameObject& animated)
        {
            for (GameObject* o = &animated; o; o = o->GetParent())
            {
                if (Moves(*o)) return o;
            }
            return &animated;
        }

        const HumanoidMap& Bones(GameObject& animated)
        {
            LocomotionRuntime& r = animated.GetMovement();
            const AnimationSet* data = animated.GetAnimator().GetData();

            if (r.mapFor != data)
            {
                r.map = data ? HumanoidMap::Detect(data->skeleton) : HumanoidMap();
                r.mapFor = data;
            }

            return r.map;
        }

        void Reset(GameObject& animated)
        {
            LocomotionRuntime& r = animated.GetMovement();
            const HumanoidMap map = r.map;
            const void* mapFor = r.mapFor;
            r = LocomotionRuntime();
            r.map = map;
            r.mapFor = mapFor;
        }

        void Drive(Scene& scene, GameObject& animated, float deltaTime)
        {
            (void)scene;
            LocomotionSettings& s = animated.GetLocomotion();
            LocomotionRuntime& r = animated.GetMovement();
            Animator& animator = animated.GetAnimator();
            const AnimationSet* data = animator.GetData();

            if (!s.enabled || !data || data->clips.empty())
            {
                return;
            }

            if (!s.HasAnyClip())
            {
                s.AutoClips(*data);
            }

            // ---- Quanto o corpo andou ----
            GameObject* mover = FindMover(animated);
            const Vector3 position = mover->GetWorldPosition();

            if (!r.hasLast)
            {
                r.lastPosition = position;
                r.hasLast = true;
            }

            if (deltaTime <= 0.0f)
            {
                return;   // pausado
            }

            Vector3 velocity = (position - r.lastPosition) / deltaTime;
            r.lastPosition = position;

            float horizontal = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
            if (horizontal > 60.0f) { horizontal = 0.0f; velocity = Vector3(0.0f, 0.0f, 0.0f); }   // teleporte

            r.speed += (horizontal - r.speed) * std::min(1.0f, deltaTime * 10.0f);
            r.verticalSpeed += (velocity.y - r.verticalSpeed) * std::min(1.0f, deltaTime * 20.0f);

            const bool hasBody = Moves(*mover);
            const bool grounded = hasBody ? mover->GetBody().grounded : std::fabs(r.verticalSpeed) < 0.6f;
            const float bodyVy = hasBody ? mover->GetBody().velocity.y : r.verticalSpeed;

            // ---- Estado ----
            const MoveState previous = r.state;
            MoveState next = previous;

            const float walk = std::max(s.walkSpeed, 0.05f);
            const float run = std::max(s.runSpeed, walk + 0.05f);
            const float idleSpeed = std::max(0.12f, walk * 0.12f);
            const bool hasWalk = HasClip(s, *data, MoveState::Walk);
            const bool hasRun = HasClip(s, *data, MoveState::Run);
            const bool wasMoving = previous == MoveState::Walk || previous == MoveState::Run;
            const bool moving = r.speed > (wasMoving ? idleSpeed * 0.7f : idleSpeed);

            auto groundState = [&]() -> MoveState
            {
                if (!moving) return MoveState::Idle;
                if (!hasRun) return MoveState::Walk;
                if (!hasWalk) return MoveState::Run;
                const float middle = (walk + run) * 0.5f;
                const float limit = previous == MoveState::Run ? middle * 0.92f : middle;
                return r.speed >= limit ? MoveState::Run : MoveState::Walk;
            };

            if (!grounded)
            {
                r.airTime += deltaTime;

                if (previous == MoveState::Jump)
                {
                    const float jumpLength = ClipDuration(*data, ClipFor(s, *data, MoveState::Jump));
                    if (bodyVy < -0.5f && HasClip(s, *data, MoveState::Fall) && r.stateTime >= std::min(jumpLength, 0.6f))
                        next = MoveState::Fall;
                }
                else if (previous != MoveState::Fall)
                {
                    if (bodyVy > 1.0f && r.airTime < 0.25f) next = MoveState::Jump;
                    else if (r.airTime > 0.18f) next = MoveState::Fall;
                }
            }
            else
            {
                if (r.airTime > 0.0f) r.lastAirTime = r.airTime;
                const bool wasInAir = previous == MoveState::Jump || previous == MoveState::Fall;
                r.airTime = 0.0f;

                if (wasInAir)
                {
                    const bool hardLanding = r.lastAirTime > 0.35f && HasClip(s, *data, MoveState::Land) && r.speed < run * 0.8f;
                    next = hardLanding ? MoveState::Land : groundState();
                }
                else if (previous == MoveState::Land)
                {
                    const float length = ClipDuration(*data, ClipFor(s, *data, MoveState::Land));
                    const bool done = animator.IsFinished() || r.stateTime >= length;
                    const bool interrupted = r.stateTime > 0.12f && r.speed > walk * 0.8f;
                    next = (done || interrupted) ? groundState() : MoveState::Land;
                }
                else
                {
                    next = groundState();
                }
            }

            const bool changed = next != previous || !r.started;
            if (next != previous) r.stateTime = 0.0f;
            else r.stateTime += deltaTime;
            r.state = next;
            r.grounded = grounded;

            // ---- Script tocando outra animacao por cima ----
            if (r.suspended)
            {
                if (r.resumeWhenFinished && animator.IsFinished())
                {
                    r.suspended = false;
                    r.resumeWhenFinished = false;
                    r.started = false;   // volta a tocar a do estado
                }
                else
                {
                    animator.rate = 1.0f;
                    return;
                }
            }

            const bool first = !r.started;
            r.started = true;

            // ---- Animacao ----
            const float fade = first ? 0.0f : 0.0f + (next == MoveState::Land ? 0.06f : next == MoveState::Jump ? 0.1f : next == MoveState::Fall ? 0.25f : 0.2f);

            if (next == MoveState::Walk || next == MoveState::Run)
            {
                // Andar e correr misturados pela velocidade (os pes nao patinam).
                const std::string walkClip = hasWalk ? s.clips[Index(MoveState::Walk)] : std::string();
                const std::string runClip = hasRun ? s.clips[Index(MoveState::Run)] : std::string();
                const std::string& base = hasWalk ? walkClip : runClip;

                float weight = 0.0f;
                float reference = hasWalk ? walk : run;

                if (hasWalk && hasRun)
                {
                    weight = std::clamp((r.speed - walk) / (run - walk), 0.0f, 1.0f);
                    reference = walk + (run - walk) * weight;
                }

                if (!base.empty())
                {
                    animator.Play(base, fade, PlayMode::Loop);
                    animator.SetBlend(weight > 0.001f ? runClip : std::string(), weight);
                }

                animator.rate = s.matchSpeed ? std::clamp(r.speed / reference, 0.35f, 2.5f) : 1.0f;
                return;
            }

            animator.rate = 1.0f;

            if (!changed && !first)
            {
                // Mesmo estado: garante a animacao (pode ter sido trocada).
                const std::string clip = ClipFor(s, *data, next);
                if (!clip.empty() && animator.GetCurrentName() == clip) return;
            }

            const std::string clip = ClipFor(s, *data, next);
            if (clip.empty()) return;

            PlayMode mode = PlayMode::Loop;
            if (next == MoveState::Jump || next == MoveState::Land) mode = PlayMode::Once;
            if (next == MoveState::Fall && !HasClip(s, *data, MoveState::Fall)) mode = PlayMode::Once;   // segura o fim do pulo

            animator.Play(clip, fade, mode);
        }

        bool WantsIK(const GameObject& animated)
        {
            const LocomotionSettings& s = animated.GetLocomotion();
            const LocomotionRuntime& r = animated.GetMovement();

            if ((s.enabled && s.feetIK) || s.lookAt || r.look.active || r.feetWeight > 0.0f || r.lookWeight > 0.0f) return true;

            for (const LocomotionRuntime::Goal& g : r.goals)
            {
                if (g.active || g.current > 0.0f) return true;
            }
            return false;
        }

        void ApplyIK(Scene& scene, GameObject& animated, float deltaTime)
        {
            Animator& animator = animated.GetAnimator();
            const AnimationSet* data = animator.GetData();
            std::vector<Matrix4>& model = animator.EditModelMatrices();

            if (!data || model.empty() || model.size() != data->skeleton.joints.size())
            {
                return;
            }

            const Skeleton& skeleton = data->skeleton;
            const HumanoidMap& map = Bones(animated);
            LocomotionSettings& s = animated.GetLocomotion();
            LocomotionRuntime& r = animated.GetMovement();
            const float dt = std::max(deltaTime, 0.0f);

            const Matrix4 world = animated.GetWorldMatrix();
            const Matrix4 inverse = world.Inverse();
            const Vector3 up(0.0f, 1.0f, 0.0f);
            const Vector3 origin = world.TransformPoint(Vector3(0.0f, 0.0f, 0.0f));
            bool changed = false;

            // ---- Pes no chao ----
            const bool feetState = r.state == MoveState::Idle || r.state == MoveState::Walk || r.state == MoveState::Run || r.state == MoveState::Land;
            const float feetTarget = (s.enabled && s.feetIK && map.HasLegs() && r.grounded && feetState && !r.suspended) ? 1.0f : 0.0f;
            r.feetWeight = Approach(r.feetWeight, feetTarget, 5.0f, dt);

            if (r.feetWeight > 0.0005f && map.HasLegs())
            {
                const HumanBone legs[2][3] = {
                    { HumanBone::UpperLegL, HumanBone::LowerLegL, HumanBone::FootL },
                    { HumanBone::UpperLegR, HumanBone::LowerLegR, HumanBone::FootR },
                };

                GameObject* mover = FindMover(animated);
                const float maxStep = std::max(s.maxStep, 0.01f);
                Vector3 ankle[2];
                Vector3 normal[2] = { up, up };
                scene.PrepareQueries();

                for (int side = 0; side < 2; ++side)
                {
                    ankle[side] = world.TransformPoint(PoseIK::JointPosition(model, map.Get(legs[side][2])));

                    const float top = std::max(ankle[side].y, origin.y + maxStep) + 0.05f;
                    const float bottom = origin.y - maxStep;
                    RaycastHit hit;
                    float offset = 0.0f;
                    r.debugValid[side] = false;

                    if (scene.Raycast(Vector3(ankle[side].x, top, ankle[side].z), Vector3(0.0f, -1.0f, 0.0f), top - bottom, hit, mover, false) &&
                        hit.normal.y > 0.5f)
                    {
                        offset = std::clamp(hit.point.y - origin.y, -maxStep, maxStep);
                        if (hit.normal.y > 0.6f) normal[side] = hit.normal;
                        r.debugValid[side] = true;
                        r.debugGround[side] = hit.point;
                    }

                    r.footOffset[side] += (offset - r.footOffset[side]) * std::min(1.0f, dt * 15.0f);
                    r.debugFoot[side] = ankle[side];
                }

                // O quadril desce para o pe mais baixo alcancar (nunca sobe).
                const float pelvis = std::min(0.0f, std::min(r.footOffset[0], r.footOffset[1]));
                r.pelvisOffset += (pelvis - r.pelvisOffset) * std::min(1.0f, dt * 12.0f);

                const float w = r.feetWeight;
                int hips = map.Get(HumanBone::Hips);
                if (hips < 0) hips = skeleton.joints[static_cast<size_t>(map.Get(HumanBone::UpperLegL))].parent;
                if (hips >= 0) PoseIK::TranslateSubtree(skeleton, model, hips, inverse.TransformDirection(up * (r.pelvisOffset * w)));

                const Vector3 upModel = inverse.TransformDirection(up).Normalized();
                const Vector3 forwardModel(0.0f, 0.0f, 1.0f);

                for (int side = 0; side < 2; ++side)
                {
                    const Vector3 target = inverse.TransformPoint(ankle[side] + up * (r.footOffset[side] * w));
                    PoseIK::TwoBone(skeleton, model, map.Get(legs[side][0]), map.Get(legs[side][1]), map.Get(legs[side][2]), target, forwardModel, 1.0f);

                    if (s.alignFeet && r.debugValid[side])
                    {
                        const int foot = map.Get(legs[side][2]);
                        const Vector3 normalModel = inverse.TransformDirection(normal[side]).Normalized();
                        const Quaternion tilt = Quaternion::Slerp(Quaternion(), Rotation::FromTo(upModel, normalModel), w);
                        PoseIK::RotateSubtree(skeleton, model, foot, tilt, PoseIK::JointPosition(model, foot));
                    }
                }

                changed = true;
            }

            // ---- Alvos do script (maos e pes) ----
            const HumanBone chains[4][3] = {
                { HumanBone::UpperArmL, HumanBone::LowerArmL, HumanBone::HandL },
                { HumanBone::UpperArmR, HumanBone::LowerArmR, HumanBone::HandR },
                { HumanBone::UpperLegL, HumanBone::LowerLegL, HumanBone::FootL },
                { HumanBone::UpperLegR, HumanBone::LowerLegR, HumanBone::FootR },
            };

            for (int i = 0; i < static_cast<int>(IKChain::Count); ++i)
            {
                LocomotionRuntime::Goal& g = r.goals[i];
                Vector3 point = g.point;

                if (g.active && g.useObject)
                {
                    GameObject* target = FindById(scene, g.object);
                    if (target) point = target->GetWorldPosition();
                    else g.active = false;
                }

                g.current = Approach(g.current, g.active ? std::clamp(g.weight, 0.0f, 1.0f) : 0.0f, 6.0f, dt);
                if (g.current <= 0.0005f) continue;

                const int root = map.Get(chains[i][0]);
                const int mid = map.Get(chains[i][1]);
                const int end = map.Get(chains[i][2]);
                if (root < 0 || mid < 0 || end < 0) continue;

                if (g.active) g.point = point;
                const Vector3 hint = i < 2 ? Vector3(0.0f, -0.3f, -1.0f) : Vector3(0.0f, 0.0f, 1.0f);
                PoseIK::TwoBone(skeleton, model, root, mid, end, inverse.TransformPoint(g.point), hint, g.current);
                changed = true;
            }

            // ---- Olhar ----
            bool hasLook = false;
            Vector3 lookPoint;
            float lookStrength = 1.0f;

            if (r.look.active)
            {
                if (r.look.useObject)
                {
                    if (GameObject* target = FindById(scene, r.look.object)) { lookPoint = LookPointOf(scene, *target); hasLook = true; }
                    else r.look.active = false;
                }
                else
                {
                    lookPoint = r.look.point;
                    hasLook = true;
                }
                lookStrength = std::clamp(r.look.weight, 0.0f, 1.0f);
            }
            else if (s.lookAt && !s.lookTarget.empty())
            {
                if (GameObject* target = scene.FindGameObject(s.lookTarget.c_str()))
                {
                    if (target != &animated && target != FindMover(animated)) { lookPoint = LookPointOf(scene, *target); hasLook = true; }
                }
            }

            const int head = map.Get(HumanBone::Head);
            float lookTarget = 0.0f;
            Vector3 wanted = r.lookDirection;
            const Vector3 forwardModel(0.0f, 0.0f, 1.0f);

            if (hasLook && head >= 0)
            {
                const Vector3 headPos = PoseIK::JointPosition(model, head);
                Vector3 direction = inverse.TransformPoint(lookPoint) - headPos;

                if (direction.Length() > 1e-4f)
                {
                    direction = direction.Normalized();
                    const float limit = std::clamp(s.lookAngle, 5.0f, 170.0f) * DegToRad;
                    const float angle = Rotation::Angle(forwardModel, direction);

                    if (angle < limit + 35.0f * DegToRad)
                    {
                        lookTarget = lookStrength;

                        if (angle > limit)
                        {
                            Vector3 axis = forwardModel.Cross(direction);
                            if (axis.Length() < 1e-5f) axis = Vector3(0.0f, 1.0f, 0.0f);
                            direction = Rotation::Rotate(Rotation::AxisAngle(axis, limit), forwardModel);
                        }
                        wanted = direction;
                    }
                }
            }

            r.lookWeight = Approach(r.lookWeight, lookTarget, 4.0f, dt);

            if (!r.lookInitialized)
            {
                r.lookDirection = wanted;
                r.lookInitialized = true;
            }
            else
            {
                r.lookDirection = Vector3::Lerp(r.lookDirection, wanted, std::min(1.0f, dt * 8.0f));
                if (r.lookDirection.Length() > 1e-5f) r.lookDirection = r.lookDirection.Normalized();
            }

            if (r.lookWeight > 0.0005f && head >= 0)
            {
                const Vector3 headLocal = PoseIK::RestLocalDirection(skeleton, head, forwardModel);

                struct Share { int joint; float amount; };
                std::vector<Share> shares;
                if (map.Get(HumanBone::Chest) >= 0) shares.push_back({ map.Get(HumanBone::Chest), 0.2f });
                if (map.Get(HumanBone::Neck) >= 0) shares.push_back({ map.Get(HumanBone::Neck), 0.3f });
                shares.push_back({ head, 0.5f });

                float remaining = 0.0f;
                for (const Share& sh : shares) remaining += sh.amount;

                for (const Share& sh : shares)
                {
                    const Vector3 current = PoseIK::CurrentDirection(model, head, headLocal);
                    const Quaternion full = Rotation::FromTo(current, r.lookDirection);
                    const float part = remaining > 0.0f ? sh.amount / remaining : 1.0f;
                    remaining -= sh.amount;

                    const Quaternion step = Quaternion::Slerp(Quaternion(), full, part * r.lookWeight);
                    PoseIK::RotateSubtree(skeleton, model, sh.joint, step, PoseIK::JointPosition(model, sh.joint));
                }

                changed = true;
            }

            if (changed)
            {
                animator.RebuildBones();
            }
        }
    }
}
