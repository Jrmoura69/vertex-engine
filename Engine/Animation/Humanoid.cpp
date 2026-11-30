#include "Humanoid.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace Vertex
{
    // ---------------------------------------------------------------
    // Rotacoes
    // ---------------------------------------------------------------
    namespace Rotation
    {
        Quaternion AxisAngle(const Vector3& axis, float radians)
        {
            const float length = axis.Length();

            if (length < 1e-8f)
            {
                return Quaternion();
            }

            const Vector3 a = axis / length;
            const float s = std::sin(radians * 0.5f);
            return Quaternion{ a.x * s, a.y * s, a.z * s, std::cos(radians * 0.5f) };
        }

        Quaternion FromTo(const Vector3& fromRaw, const Vector3& toRaw)
        {
            const float lf = fromRaw.Length();
            const float lt = toRaw.Length();

            if (lf < 1e-8f || lt < 1e-8f)
            {
                return Quaternion();
            }

            const Vector3 from = fromRaw / lf;
            const Vector3 to = toRaw / lt;
            const float d = from.Dot(to);

            if (d > 0.999999f)
            {
                return Quaternion();
            }

            if (d < -0.999999f)
            {
                // Meia volta: qualquer eixo perpendicular serve.
                Vector3 axis = Vector3(1.0f, 0.0f, 0.0f).Cross(from);
                if (axis.Length() < 1e-4f) axis = Vector3(0.0f, 1.0f, 0.0f).Cross(from);
                return AxisAngle(axis, 3.14159265f);
            }

            const Vector3 c = from.Cross(to);
            return Quaternion{ c.x, c.y, c.z, 1.0f + d }.Normalized();
        }

        Quaternion Multiply(const Quaternion& a, const Quaternion& b)
        {
            return Quaternion{
                a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
            };
        }

        Vector3 Rotate(const Quaternion& q, const Vector3& v)
        {
            const Vector3 u(q.x, q.y, q.z);
            const Vector3 t = u.Cross(v) * 2.0f;
            return v + t * q.w + u.Cross(t);
        }

        float Angle(const Vector3& a, const Vector3& b)
        {
            const float la = a.Length();
            const float lb = b.Length();
            if (la < 1e-8f || lb < 1e-8f) return 0.0f;
            return std::acos(std::clamp(a.Dot(b) / (la * lb), -1.0f, 1.0f));
        }
    }

    // ---------------------------------------------------------------
    // Ossos humanos
    // ---------------------------------------------------------------
    const char* HumanBoneLabel(HumanBone bone)
    {
        static const char* const names[] = {
            "Quadril", "Coluna", "Peito", "Pescoço", "Cabeça",
            "Coxa esquerda", "Canela esquerda", "Pé esquerdo",
            "Coxa direita", "Canela direita", "Pé direito",
            "Braço esquerdo", "Antebraço esquerdo", "Mão esquerda",
            "Braço direito", "Antebraço direito", "Mão direita",
        };
        const int i = static_cast<int>(bone);
        return i >= 0 && i < static_cast<int>(HumanBone::Count) ? names[i] : "";
    }

    HumanoidMap::HumanoidMap()
    {
        std::fill(std::begin(bones), std::end(bones), -1);
    }

    bool HumanoidMap::HasLegs() const
    {
        return Get(HumanBone::UpperLegL) >= 0 && Get(HumanBone::LowerLegL) >= 0 && Get(HumanBone::FootL) >= 0 &&
               Get(HumanBone::UpperLegR) >= 0 && Get(HumanBone::LowerLegR) >= 0 && Get(HumanBone::FootR) >= 0;
    }

    bool HumanoidMap::HasArms() const
    {
        return Get(HumanBone::UpperArmL) >= 0 && Get(HumanBone::LowerArmL) >= 0 && Get(HumanBone::HandL) >= 0 &&
               Get(HumanBone::UpperArmR) >= 0 && Get(HumanBone::LowerArmR) >= 0 && Get(HumanBone::HandR) >= 0;
    }

    bool HumanoidMap::HasHead() const
    {
        return Get(HumanBone::Head) >= 0;
    }

    int HumanoidMap::Found() const
    {
        int count = 0;
        for (int b : bones) if (b >= 0) ++count;
        return count;
    }

    namespace
    {
        std::string Lower(const std::string& text)
        {
            std::string out = text;
            for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return out;
        }

        bool Has(const std::string& text, const char* word)
        {
            return text.find(word) != std::string::npos;
        }

        bool IsSeparator(char c)
        {
            return c == '.' || c == '_' || c == '-' || c == ' ' || c == ':' || c == '|';
        }

        std::vector<std::string> Tokens(const std::string& lower)
        {
            std::vector<std::string> out;
            std::string current;
            for (char c : lower)
            {
                if (IsSeparator(c)) { if (!current.empty()) out.push_back(current); current.clear(); }
                else current += c;
            }
            if (!current.empty()) out.push_back(current);
            return out;
        }

        bool IsSideToken(const std::string& t, int& side)
        {
            static const char* const left[] = { "l", "left", "esq", "esquerdo", "esquerda", "e" };
            static const char* const right[] = { "r", "right", "dir", "direito", "direita", "d" };
            for (const char* w : left) if (t == w) { side = -1; return true; }
            for (const char* w : right) if (t == w) { side = 1; return true; }
            return false;
        }

        // -1 esquerda, 1 direita, 0 nao sei.
        int SideOf(const std::string& raw)
        {
            const std::string s = Lower(raw);
            const std::vector<std::string> tokens = Tokens(s);

            // Pedaco separado: "Foot.L", "l_hand", "Pe_Esq", "mao.dir"
            for (size_t i = 0; i < tokens.size(); ++i)
            {
                int side = 0;
                // "e"/"d" sozinhos so no fim (senao "e" de "pe e mao" confunde)
                if ((tokens[i] == "e" || tokens[i] == "d") && i + 1 != tokens.size()) continue;
                if (tokens.size() > 1 && IsSideToken(tokens[i], side)) return side;
            }

            if (Has(s, "left") || Has(s, "esquerd")) return -1;
            if (Has(s, "right") || Has(s, "direit")) return 1;

            // "LegL" (minuscula seguida de L/R maiusculo no fim)
            const size_t n = raw.size();
            if (n >= 2 && std::islower(static_cast<unsigned char>(raw[n - 2])))
            {
                if (raw[n - 1] == 'L') return -1;
                if (raw[n - 1] == 'R') return 1;
            }

            return 0;
        }

        // Nome sem prefixo do Mixamo, sem lados e sem separadores.
        std::string Core(const std::string& raw)
        {
            std::string s = Lower(raw);

            const size_t colon = s.rfind(':');
            if (colon != std::string::npos) s = s.substr(colon + 1);
            if (s.rfind("mixamorig", 0) == 0) s = s.substr(9);

            const std::vector<std::string> tokens = Tokens(s);
            std::string out;

            for (const std::string& t : tokens)
            {
                int side = 0;
                if (tokens.size() > 1 && IsSideToken(t, side)) continue;
                out += t;
            }

            for (const char* word : { "left", "right", "esquerdo", "esquerda", "direito", "direita" })
            {
                size_t p;
                while ((p = out.find(word)) != std::string::npos) out.erase(p, std::string(word).size());
            }

            return out;
        }

        bool IsFinger(const std::string& c)
        {
            return Has(c, "thumb") || Has(c, "index") || Has(c, "middle") || Has(c, "ring") || Has(c, "pinky") ||
                   Has(c, "finger") || Has(c, "dedo") || Has(c, "polegar");
        }

        enum class Part { None, Hips, Spine, Chest, Neck, Head, UpperLeg, LowerLeg, Foot, UpperArm, LowerArm, Hand };

        Part PartOf(const std::string& raw)
        {
            const std::string c = Core(raw);
            if (c.empty()) return Part::None;

            const size_t n = c.size();
            const bool endHelper = n > 3 && c.compare(n - 3, 3, "end") == 0;
            if (endHelper || Has(c, "top") || Has(c, "toe") || Has(c, "ik") || Has(c, "pole") || Has(c, "twist")) return Part::None;

            if (Has(c, "foot") || Has(c, "ankle") || Has(c, "tornozelo") || c == "pe" || c == "p\xc3\xa9") return Part::Foot;
            if (IsFinger(c)) return Part::None;
            if (Has(c, "hand") || Has(c, "wrist") || Has(c, "pulso") || c == "mao" || c == "m\xc3\xa3o") return Part::Hand;
            if (Has(c, "forearm") || Has(c, "lowerarm") || Has(c, "elbow") || Has(c, "antebra")) return Part::LowerArm;
            if (Has(c, "upperarm") || c == "arm" || Has(c, "bra\xc3\xa7o") || c == "braco" || (Has(c, "arm") && !Has(c, "fore") && !Has(c, "lower"))) return Part::UpperArm;
            if (Has(c, "upleg") || Has(c, "upperleg") || Has(c, "thigh") || Has(c, "coxa") || Has(c, "femur")) return Part::UpperLeg;
            if (Has(c, "lowerleg") || Has(c, "calf") || Has(c, "shin") || Has(c, "canela") || Has(c, "knee") || Has(c, "leg") || Has(c, "perna")) return Part::LowerLeg;
            if (Has(c, "head") || Has(c, "cabe")) return Part::Head;
            if (Has(c, "neck") || Has(c, "pesco")) return Part::Neck;
            if (Has(c, "hips") || Has(c, "pelvis") || c == "hip" || Has(c, "quadril") || Has(c, "bacia")) return Part::Hips;
            if (Has(c, "chest") || Has(c, "peito") || Has(c, "upperchest")) return Part::Chest;
            if (Has(c, "spine") || Has(c, "abdomen") || Has(c, "torso") || Has(c, "coluna") || Has(c, "tronco")) return Part::Spine;
            return Part::None;
        }

        Vector3 RestPosition(const Skeleton& skeleton, int joint)
        {
            const Matrix4 m = skeleton.joints[static_cast<size_t>(joint)].inverseRest.Inverse();
            return Vector3(m.m[12], m.m[13], m.m[14]);
        }

        bool IsAncestor(const Skeleton& skeleton, int ancestor, int joint)
        {
            for (int p = joint; p >= 0; p = skeleton.joints[static_cast<size_t>(p)].parent)
            {
                if (p == ancestor) return true;
            }
            return false;
        }

        int Parent(const Skeleton& skeleton, int joint)
        {
            return joint >= 0 ? skeleton.joints[static_cast<size_t>(joint)].parent : -1;
        }
    }

    HumanoidMap HumanoidMap::Detect(const Skeleton& skeleton)
    {
        HumanoidMap map;
        const int count = static_cast<int>(skeleton.joints.size());

        if (count == 0)
        {
            return map;
        }

        auto set = [&map](HumanBone bone, int joint)
        {
            int& slot = map.bones[static_cast<int>(bone)];
            if (slot < 0) slot = joint;
        };

        std::vector<int> spines;

        for (int i = 0; i < count; ++i)
        {
            const std::string& name = skeleton.joints[static_cast<size_t>(i)].name;
            const Part part = PartOf(name);
            if (part == Part::None) continue;

            int side = SideOf(name);
            if (side == 0 && part >= Part::UpperLeg)
            {
                // Sem lado no nome: decide pela posicao (+X = esquerda do personagem).
                const float x = RestPosition(skeleton, i).x;
                side = x > 0.001f ? -1 : (x < -0.001f ? 1 : 0);
            }
            const bool left = side < 0;

            switch (part)
            {
            case Part::Hips: set(HumanBone::Hips, i); break;
            case Part::Spine: spines.push_back(i); break;
            case Part::Chest: set(HumanBone::Chest, i); break;
            case Part::Neck: set(HumanBone::Neck, i); break;
            case Part::Head: set(HumanBone::Head, i); break;
            case Part::UpperLeg: if (side) set(left ? HumanBone::UpperLegL : HumanBone::UpperLegR, i); break;
            case Part::LowerLeg: if (side) set(left ? HumanBone::LowerLegL : HumanBone::LowerLegR, i); break;
            case Part::Foot: if (side) set(left ? HumanBone::FootL : HumanBone::FootR, i); break;
            case Part::UpperArm: if (side) set(left ? HumanBone::UpperArmL : HumanBone::UpperArmR, i); break;
            case Part::LowerArm: if (side) set(left ? HumanBone::LowerArmL : HumanBone::LowerArmR, i); break;
            case Part::Hand: if (side) set(left ? HumanBone::HandL : HumanBone::HandR, i); break;
            default: break;
            }
        }

        // A hierarquia manda: o pai do pe e a canela, o pai dela a coxa
        // (nomes como "Leg" e "UpLeg" ficam certos mesmo se confundirem).
        auto chain = [&](HumanBone end, HumanBone mid, HumanBone root)
        {
            const int e = map.Get(end);
            if (e < 0) return;
            const int m = Parent(skeleton, e);
            const int r = Parent(skeleton, m);
            if (m < 0 || r < 0)
            {
                map.bones[static_cast<int>(end)] = -1;
                return;
            }
            map.bones[static_cast<int>(mid)] = m;
            map.bones[static_cast<int>(root)] = r;
        };

        chain(HumanBone::FootL, HumanBone::LowerLegL, HumanBone::UpperLegL);
        chain(HumanBone::FootR, HumanBone::LowerLegR, HumanBone::UpperLegR);
        chain(HumanBone::HandL, HumanBone::LowerArmL, HumanBone::UpperArmL);
        chain(HumanBone::HandR, HumanBone::LowerArmR, HumanBone::UpperArmR);

        // Os dois lados nao podem ser o mesmo osso.
        for (int i = 0; i < 3; ++i)
        {
            const int l = static_cast<int>(HumanBone::UpperLegL) + i;
            const int r = static_cast<int>(HumanBone::UpperLegR) + i;
            if (map.bones[l] >= 0 && map.bones[l] == map.bones[r]) { map.bones[l] = -1; map.bones[r] = -1; }
            const int la = static_cast<int>(HumanBone::UpperArmL) + i;
            const int ra = static_cast<int>(HumanBone::UpperArmR) + i;
            if (map.bones[la] >= 0 && map.bones[la] == map.bones[ra]) { map.bones[la] = -1; map.bones[ra] = -1; }
        }

        // Pescoco = pai da cabeca; peito = pai do pescoco.
        if (map.Get(HumanBone::Head) >= 0 && map.Get(HumanBone::Neck) < 0)
        {
            const int p = Parent(skeleton, map.Get(HumanBone::Head));
            if (p >= 0 && PartOf(skeleton.joints[static_cast<size_t>(p)].name) != Part::Hips) map.bones[static_cast<int>(HumanBone::Neck)] = p;
        }

        // Coluna: a primeira da lista; peito: a ultima antes do pescoco.
        if (!spines.empty())
        {
            map.bones[static_cast<int>(HumanBone::Spine)] = spines.front();

            if (map.Get(HumanBone::Chest) < 0 && spines.size() > 1)
            {
                map.bones[static_cast<int>(HumanBone::Chest)] = spines.back();
            }
        }

        if (map.Get(HumanBone::Chest) < 0 && map.Get(HumanBone::Neck) >= 0)
        {
            const int p = Parent(skeleton, map.Get(HumanBone::Neck));
            if (p >= 0 && p != map.Get(HumanBone::Spine) && PartOf(skeleton.joints[static_cast<size_t>(p)].name) != Part::Hips)
                map.bones[static_cast<int>(HumanBone::Chest)] = p;
        }

        // Quadril: ancestral comum das coxas.
        if (map.Get(HumanBone::Hips) < 0 && map.Get(HumanBone::UpperLegL) >= 0)
        {
            for (int p = Parent(skeleton, map.Get(HumanBone::UpperLegL)); p >= 0; p = Parent(skeleton, p))
            {
                if (map.Get(HumanBone::UpperLegR) < 0 || IsAncestor(skeleton, p, map.Get(HumanBone::UpperLegR)))
                {
                    map.bones[static_cast<int>(HumanBone::Hips)] = p;
                    break;
                }
            }
        }

        return map;
    }

    // ---------------------------------------------------------------
    // IK nas matrizes do espaco do modelo
    // ---------------------------------------------------------------
    namespace PoseIK
    {
        Vector3 JointPosition(const std::vector<Matrix4>& model, int joint)
        {
            const Matrix4& m = model[static_cast<size_t>(joint)];
            return Vector3(m.m[12], m.m[13], m.m[14]);
        }

        namespace
        {
            template <typename Fn>
            void ForSubtree(const Skeleton& skeleton, int joint, Fn&& fn)
            {
                const int count = static_cast<int>(skeleton.joints.size());
                std::vector<char> inside(static_cast<size_t>(count), 0);
                inside[static_cast<size_t>(joint)] = 1;
                fn(joint);

                for (int j = joint + 1; j < count; ++j)
                {
                    const int p = skeleton.joints[static_cast<size_t>(j)].parent;
                    if (p >= 0 && inside[static_cast<size_t>(p)])
                    {
                        inside[static_cast<size_t>(j)] = 1;
                        fn(j);
                    }
                }
            }
        }

        void RotateSubtree(const Skeleton& skeleton, std::vector<Matrix4>& model, int joint, const Quaternion& rotation, const Vector3& pivot)
        {
            if (joint < 0 || joint >= static_cast<int>(model.size())) return;

            JointPose pose;
            pose.rotation = rotation;
            const Matrix4 transform = Matrix4::Translation(pivot) * pose.ToMatrix() * Matrix4::Translation(-pivot);

            ForSubtree(skeleton, joint, [&](int j) { model[static_cast<size_t>(j)] = transform * model[static_cast<size_t>(j)]; });
        }

        void TranslateSubtree(const Skeleton& skeleton, std::vector<Matrix4>& model, int joint, const Vector3& offset)
        {
            if (joint < 0 || joint >= static_cast<int>(model.size())) return;

            ForSubtree(skeleton, joint, [&](int j)
            {
                Matrix4& m = model[static_cast<size_t>(j)];
                m.m[12] += offset.x;
                m.m[13] += offset.y;
                m.m[14] += offset.z;
            });
        }

        bool TwoBone(const Skeleton& skeleton, std::vector<Matrix4>& model, int root, int mid, int end,
                     const Vector3& targetRaw, const Vector3& bendHint, float weight)
        {
            const int count = static_cast<int>(model.size());
            if (root < 0 || mid < 0 || end < 0 || root >= count || mid >= count || end >= count) return false;

            weight = std::clamp(weight, 0.0f, 1.0f);
            if (weight <= 0.0f) return true;

            const Vector3 a = JointPosition(model, root);
            const Vector3 b = JointPosition(model, mid);
            const Vector3 c = JointPosition(model, end);

            const float lab = (b - a).Length();
            const float lbc = (c - b).Length();
            if (lab < 1e-5f || lbc < 1e-5f) return false;

            const Vector3 target = c + (targetRaw - c) * weight;

            // Para onde o joelho aponta agora (ou a dica, se esticado).
            const Vector3 acDir = (c - a).Length() > 1e-6f ? (c - a).Normalized() : Vector3(0.0f, -1.0f, 0.0f);
            Vector3 bend = (b - a) - acDir * (b - a).Dot(acDir);
            if (bend.Length() < 1e-3f * lab) bend = bendHint - acDir * bendHint.Dot(acDir);
            if (bend.Length() < 1e-6f) bend = Vector3(0.0f, 0.0f, 1.0f);

            // 1) Abre ou fecha o joelho ate a distancia certa.
            const float lat = std::clamp((target - a).Length(), std::fabs(lab - lbc) + 1e-4f, (lab + lbc) * 0.9999f);
            const float current = Rotation::Angle(a - b, c - b);
            const float wanted = std::acos(std::clamp((lab * lab + lbc * lbc - lat * lat) / (2.0f * lab * lbc), -1.0f, 1.0f));

            Vector3 axis = (a - b).Cross(c - b);
            if (axis.Length() < 1e-6f) axis = (a - b).Cross(bend);
            if (axis.Length() < 1e-6f) axis = Vector3(1.0f, 0.0f, 0.0f);

            RotateSubtree(skeleton, model, mid, Rotation::AxisAngle(axis, wanted - current), b);

            // 2) Aponta o membro inteiro para o alvo.
            const Vector3 c2 = JointPosition(model, end);
            RotateSubtree(skeleton, model, root, Rotation::FromTo(c2 - a, target - a), a);

            // 3) Gira em volta da linha raiz-alvo para o joelho voltar a apontar como antes.
            const Vector3 toTarget = target - a;
            if (toTarget.Length() > 1e-6f)
            {
                const Vector3 n = toTarget.Normalized();
                const Vector3 b3 = JointPosition(model, mid);
                const Vector3 u = (b3 - a) - n * (b3 - a).Dot(n);
                const Vector3 v = bend - n * bend.Dot(n);

                if (u.Length() > 1e-6f && v.Length() > 1e-6f)
                {
                    const float angle = std::atan2(u.Cross(v).Dot(n), u.Dot(v));
                    RotateSubtree(skeleton, model, root, Rotation::AxisAngle(n, angle), a);
                }
            }

            return true;
        }

        Vector3 RestLocalDirection(const Skeleton& skeleton, int joint, const Vector3& modelDirection)
        {
            if (joint < 0 || joint >= static_cast<int>(skeleton.joints.size())) return modelDirection;
            // inverseRest leva do modelo para o osso (em descanso).
            const Vector3 d = skeleton.joints[static_cast<size_t>(joint)].inverseRest.TransformDirection(modelDirection);
            return d.Length() > 1e-8f ? d.Normalized() : modelDirection;
        }

        Vector3 CurrentDirection(const std::vector<Matrix4>& model, int joint, const Vector3& localDirection)
        {
            const Vector3 d = model[static_cast<size_t>(joint)].TransformDirection(localDirection);
            return d.Length() > 1e-8f ? d.Normalized() : Vector3(0.0f, 0.0f, 1.0f);
        }
    }

    // ---------------------------------------------------------------
    // Estados
    // ---------------------------------------------------------------
    const char* MoveStateId(MoveState state)
    {
        static const char* const ids[] = { "parado", "andando", "correndo", "pulando", "caindo", "aterrissando" };
        const int i = static_cast<int>(state);
        return i >= 0 && i < static_cast<int>(MoveState::Count) ? ids[i] : "";
    }

    const char* MoveStateLabel(MoveState state)
    {
        static const char* const labels[] = { "Parado", "Andando", "Correndo", "Pulando", "Caindo", "Aterrissando" };
        const int i = static_cast<int>(state);
        return i >= 0 && i < static_cast<int>(MoveState::Count) ? labels[i] : "";
    }

    bool IKChainFromName(const std::string& raw, IKChain& out)
    {
        std::string s;
        for (char c : Lower(raw)) if (!IsSeparator(c)) s += c;

        if (s == "maoesquerda" || s == "m\xc3\xa3oesquerda" || s == "lefthand") { out = IKChain::LeftHand; return true; }
        if (s == "maodireita" || s == "m\xc3\xa3odireita" || s == "righthand") { out = IKChain::RightHand; return true; }
        if (s == "peesquerdo" || s == "p\xc3\xa9" "esquerdo" || s == "leftfoot") { out = IKChain::LeftFoot; return true; }
        if (s == "pedireito" || s == "p\xc3\xa9" "direito" || s == "rightfoot") { out = IKChain::RightFoot; return true; }
        return false;
    }

    bool LocomotionSettings::HasAnyClip() const
    {
        for (const std::string& c : clips) if (!c.empty()) return true;
        return false;
    }

    int LocomotionSettings::AutoClips(const AnimationSet& set)
    {
        // Ordem importa: "Running Jump" e pulo, "Jump Land" e aterrissar.
        static const MoveState order[] = { MoveState::Land, MoveState::Fall, MoveState::Jump, MoveState::Run, MoveState::Walk, MoveState::Idle };
        static const std::vector<const char*> words[] = {
            { "idle", "parado", "stand", "breath", "respir", "espera" },               // Idle
            { "walk", "andar", "andando", "caminh" },                                   // Walk
            { "run", "corre", "sprint", "jog" },                                        // Run
            { "jump", "pulo", "pular", "pulando", "salto", "saltar" },                  // Jump
            { "fall", "cair", "caindo", "queda", "falling", "inair", "noar" },          // Fall
            { "land", "aterr", "pous" },                                                // Land
        };

        std::string best[static_cast<int>(MoveState::Count)];

        for (const AnimationClip& clip : set.clips)
        {
            const std::string name = Lower(clip.name);

            for (MoveState state : order)
            {
                bool match = false;
                for (const char* w : words[static_cast<int>(state)]) if (Has(name, w)) { match = true; break; }
                if (!match) continue;

                std::string& slot = best[static_cast<int>(state)];
                if (slot.empty() || clip.name.size() < slot.size()) slot = clip.name;
                break;
            }
        }

        int found = 0;
        for (int i = 0; i < static_cast<int>(MoveState::Count); ++i)
        {
            if (clips[i].empty() && !best[i].empty()) clips[i] = best[i];
            if (!clips[i].empty()) ++found;
        }
        return found;
    }
}
