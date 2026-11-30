#include "SmartSetup.h"

#include "Animation/Animation.h"
#include "Rendering/Mesh.h"
#include "Scenes/GameObject.h"
#include "Scenes/Scene.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

namespace VertexEditor
{
    namespace
    {
        constexpr const char* ControlScript = "Assets/Mechanics/ControlePersonagem.lua";
        constexpr const char* CameraScript = "Assets/Mechanics/CameraTerceiraPessoa.lua";
        constexpr const char* InventoryScript = "Assets/Mechanics/Inventario.lua";
        constexpr const char* HealthBarScript = "Assets/Mechanics/BarraVida.lua";
        constexpr const char* EnemyScript = "Assets/Mechanics/Inimigo.lua";
        constexpr const char* VehicleScript = "Assets/Mechanics/ControleVeiculo.lua";
        constexpr const char* DoorScript = "Assets/Mechanics/Porta.lua";
        constexpr const char* InteractScript = "Assets/Mechanics/Interagivel.lua";
        constexpr const char* CollectibleScript = "Assets/Mechanics/Coletavel.lua";
        constexpr float Pi = 3.14159265f;

        bool IsDescendant(const Vertex::GameObject* object, const Vertex::GameObject* root);

        bool HasWord(const std::string& lowered, std::initializer_list<const char*> words)
        {
            for (const char* word : words)
            {
                if (lowered.find(word) != std::string::npos) return true;
            }

            return false;
        }

        struct PartBox
        {
            Vertex::GameObject* object = nullptr;
            Vertex::Vector3 lo, hi;
        };

        bool WorldBox(const Vertex::GameObject& part, Vertex::Vector3& lo, Vertex::Vector3& hi)
        {
            const Vertex::Mesh* mesh = part.GetMesh();
            if (!mesh || mesh->GetVertexCount() == 0) return false;
            lo = Vertex::Vector3(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
            hi = lo * -1.0f;
            const Vertex::Matrix4 world = part.GetWorldMatrix();

            for (const auto& vertex : mesh->GetVertices())
            {
                const Vertex::Vector3 p = world.TransformPoint(vertex.position);
                lo = Vertex::Vector3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
                hi = Vertex::Vector3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
            }

            return true;
        }

        // O objeto e todos os descendentes com malha.
        std::vector<PartBox> MeshParts(Vertex::Scene& scene, const Vertex::GameObject& root)
        {
            std::vector<PartBox> parts;
            PartBox box;

            if (WorldBox(root, box.lo, box.hi))
            {
                box.object = const_cast<Vertex::GameObject*>(&root);
                parts.push_back(box);
            }

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* part = scene.GetGameObject(i);
                if (part && IsDescendant(part, &root) && WorldBox(*part, box.lo, box.hi))
                {
                    box.object = part;
                    parts.push_back(box);
                }
            }

            return parts;
        }

        // Tira colisores do objeto e dos filhos (quem colide e o pai montado).
        void StripColliders(Vertex::Scene& scene, Vertex::GameObject& root)
        {
            if (root.HasCollider()) root.RemoveCollider();

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* part = scene.GetGameObject(i);
                if (part && IsDescendant(part, &root) && part->HasCollider()) part->RemoveCollider();
            }
        }

        // Matriz local (posicao, angulos Y-X-Z, escala) -> Transform.
        void SetLocalFromMatrix(Vertex::GameObject& object, const Vertex::Matrix4& m)
        {
            const Vertex::Vector3 c0(m.m[0], m.m[1], m.m[2]);
            const Vertex::Vector3 c1(m.m[4], m.m[5], m.m[6]);
            const Vertex::Vector3 c2(m.m[8], m.m[9], m.m[10]);
            const Vertex::Vector3 scale(c0.Length(), c1.Length(), c2.Length());
            Vertex::Matrix4 rotation = Vertex::Matrix4::Identity();
            const Vertex::Vector3 n0 = c0 * (1.0f / std::max(scale.x, 1e-6f));
            const Vertex::Vector3 n1 = c1 * (1.0f / std::max(scale.y, 1e-6f));
            const Vertex::Vector3 n2 = c2 * (1.0f / std::max(scale.z, 1e-6f));
            rotation.m[0] = n0.x; rotation.m[1] = n0.y; rotation.m[2] = n0.z;
            rotation.m[4] = n1.x; rotation.m[5] = n1.y; rotation.m[6] = n1.z;
            rotation.m[8] = n2.x; rotation.m[9] = n2.y; rotation.m[10] = n2.z;

            Vertex::Transform& transform = object.GetTransform();
            transform.position = Vertex::Vector3(m.m[12], m.m[13], m.m[14]);
            transform.rotation = EulerFromMatrix(rotation);
            transform.scale = scale;
        }

        // Camera em terceira pessoa seguindo 'target' (reaproveita a que existir).
        void FollowCamera(Vertex::Scene& scene, Vertex::GameObject& target, float distance, float lookHeight, std::vector<std::string>* report)
        {
            auto note = [report](const std::string& text) { if (report) report->push_back(text); };

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* candidate = scene.GetGameObject(i);
                const std::string script = candidate ? candidate->GetScript() : std::string();

                if (script.size() >= 24 && script.compare(script.size() - 24, 24, "CameraTerceiraPessoa.lua") == 0 && script.find("Mechanics") == std::string::npos)
                {
                    candidate->SetProperty("alvo", Vertex::PropertyValue(std::string(target.GetName())));
                    candidate->SetProperty("distancia", Vertex::PropertyValue(distance));
                    note("Câmera do script \"" + std::string(candidate->GetName()) + "\" passou a seguir \"" + std::string(target.GetName()) + "\"");
                    return;
                }
            }

            Vertex::GameObject* camera = nullptr;

            for (size_t i = 0; i < scene.GetGameObjectCount() && !camera; ++i)
            {
                Vertex::GameObject* candidate = scene.GetGameObject(i);
                if (candidate && candidate->FindMechanic("Câmera em terceira pessoa")) camera = candidate;
            }

            if (!camera)
            {
                camera = &scene.CreateGameObject(UniqueObjectName(scene, "Câmera do jogador").c_str());
                camera->GetMechanics().push_back(Vertex::Mechanic::Make("Câmera em terceira pessoa", CameraScript));
                note("Câmera em terceira pessoa nova (\"" + std::string(camera->GetName()) + "\")");
            }
            else
            {
                note("Câmera em terceira pessoa existente passou a seguir \"" + std::string(target.GetName()) + "\"");
            }

            Vertex::Mechanic* mechanic = camera->FindMechanic("Câmera em terceira pessoa");
            mechanic->params["alvo"] = std::string(target.GetName());
            mechanic->params["distancia"] = distance;
            mechanic->params["alturaOlhar"] = lookHeight;
        }

        std::string Lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        bool IsDescendant(const Vertex::GameObject* object, const Vertex::GameObject* root)
        {
            for (const Vertex::GameObject* p = object ? object->GetParent() : nullptr; p; p = p->GetParent())
            {
                if (p == root) return true;
            }

            return false;
        }

        // Palavras de cada papel (minusculas). As primeiras valem mais.
        const std::vector<std::string>& Keywords(SmartRole role)
        {
            static const std::vector<std::string> table[] = {
                { "idle", "parado", "stand", "breath", "rest", "wait", "pose" },
                { "walk", "andar", "andando", "caminhar", "stroll" },
                { "run", "correr", "correndo", "sprint", "jog" },
                { "jump", "pular", "pulo", "pulando", "salto", "leap" },
                { "attack", "ataque", "atacar", "punch", "slash", "kick", "swing", "strike", "shoot", "soco" },
                { "death", "die", "dying", "dead", "morrer", "morte", "morto" },
            };
            return table[static_cast<int>(role)];
        }

        // Palavras que estragam o papel (ex.: "WalkBack" nao e andar para frente).
        bool Spoils(const std::string& lowered, SmartRole role)
        {
            static const char* bad[] = { "back", "tras", "left", "right", "esquerda", "direita", "strafe", "turn", "crouch", "hit", "dano" };

            for (const char* word : bad)
            {
                if (lowered.find(word) != std::string::npos)
                {
                    // "hit" so estraga ataque/parado; "turn"/"strafe" estragam andar e correr.
                    if (role == SmartRole::Death) return false;
                    return true;
                }
            }

            return false;
        }

        void AddMechanic(Vertex::GameObject& object, const char* type, const char* script)
        {
            if (!object.FindMechanic(type))
            {
                object.GetMechanics().push_back(Vertex::Mechanic::Make(type, script));
            }
        }

        // Monta a capsula e poe o modelo dentro dela, sem tirar do lugar.
        Vertex::GameObject* BuildRig(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis, const std::string& name,
                                     float radius, float height, bool facesPlusZ)
        {
            if (!analysis.valid)
            {
                return nullptr;
            }

            const Vertex::Vector3 center((analysis.boundsMin.x + analysis.boundsMax.x) * 0.5f, analysis.boundsMin.y,
                                         (analysis.boundsMin.z + analysis.boundsMax.z) * 0.5f);
            height = std::max(height, radius * 2.0f + 0.05f);

            Vertex::GameObject& root = scene.CreateGameObject(UniqueObjectName(scene, name).c_str());
            root.GetTransform().SetPosition(Vertex::Vector3(center.x, center.y + height * 0.5f, center.z));
            root.SetCapsuleCollider(radius, std::max(0.0f, height * 0.5f - radius));
            root.SetBodyType(Vertex::BodyType::Character);
            root.GetBody().stepHeight = std::clamp(height * 0.2f, 0.2f, 0.5f);
            root.GetBody().maxSlope = 50.0f;
            root.GetBody().friction = 0.0f;
            root.GetBody().restitution = 0.0f;

            // O modelo vira filho: mesma posicao no mundo (sem giro/escala no pai).
            const Vertex::Vector3 world = model.GetWorldPosition();
            const Vertex::Vector3 rootPosition = root.GetTransform().position;
            model.SetParent(&root);
            model.GetTransform().position = world - rootPosition;

            // A frente da jogabilidade e +Z; modelo virado para -Z gira 180.
            if (!facesPlusZ)
            {
                model.GetTransform().rotation.y += 3.14159265f;
            }

            // O modelo nao precisa de colisor proprio (a capsula cuida).
            if (model.HasCollider() && model.GetBody().type != Vertex::BodyType::Static)
            {
                model.SetBodyType(Vertex::BodyType::Static);
            }

            model.RemoveCollider();
            return &root;
        }

        void SetRoles(Vertex::Mechanic& mechanic, const std::string* roles, bool player)
        {
            const char* keys[] = { "animParado", "animAndar", "animCorrer", player ? "animPular" : nullptr, "animAtacar", "animMorrer" };

            for (int i = 0; i < static_cast<int>(SmartRole::Count); ++i)
            {
                if (keys[i]) mechanic.params[keys[i]] = roles[i];
            }
        }
    }

    namespace
    {
        // Modelo com pernas de verdade (coxa, canela, pe): liga o Movimento
        // (estados automaticos e pes no chao) com as animacoes escolhidas.
        bool EnableMovement(Vertex::Scene& scene, Vertex::GameObject& root, const std::string* roles, bool player, std::vector<std::string>* report)
        {
            Vertex::GameObject* animated = root.HasAnimator() ? &root : nullptr;

            for (size_t i = 0; i < scene.GetGameObjectCount() && !animated; ++i)
            {
                Vertex::GameObject* o = scene.GetGameObject(i);
                if (!o || !o->HasAnimator()) continue;
                for (const Vertex::GameObject* p = o->GetParent(); p; p = p->GetParent())
                {
                    if (p == &root) { animated = o; break; }
                }
            }

            if (!animated || !animated->GetAnimator().GetData()) return false;

            const Vertex::AnimationSet& data = *animated->GetAnimator().GetData();
            if (!Vertex::HumanoidMap::Detect(data.skeleton).HasLegs()) return false;

            Vertex::LocomotionSettings& m = animated->GetLocomotion();
            m.enabled = true;
            m.clips[static_cast<int>(Vertex::MoveState::Idle)] = roles[static_cast<int>(SmartRole::Idle)];
            m.clips[static_cast<int>(Vertex::MoveState::Walk)] = roles[static_cast<int>(SmartRole::Walk)];
            m.clips[static_cast<int>(Vertex::MoveState::Run)] = roles[static_cast<int>(SmartRole::Run)];
            if (player) m.clips[static_cast<int>(Vertex::MoveState::Jump)] = roles[static_cast<int>(SmartRole::Jump)];
            m.AutoClips(data);

            if (report) report->push_back("Movimento: troca sozinho parado/andando/correndo/pulando/caindo e pés no chão (IK)");
            return true;
        }
    }

    const char* SmartRoleName(SmartRole role)
    {
        switch (role)
        {
        case SmartRole::Idle: return "Parado";
        case SmartRole::Walk: return "Andando";
        case SmartRole::Run: return "Correndo";
        case SmartRole::Jump: return "Pulando";
        case SmartRole::Attack: return "Atacando";
        case SmartRole::Death: return "Morrendo";
        default: return "";
        }
    }

    bool SmartAnalysis::Suggests(SmartProfile profile) const
    {
        for (const SmartSuggestion& suggestion : suggestions)
        {
            if (suggestion.profile == profile) return true;
        }

        return false;
    }

    std::string MatchClip(const std::vector<std::string>& clips, SmartRole role)
    {
        const std::vector<std::string>& words = Keywords(role);
        std::string best;
        int bestScore = std::numeric_limits<int>::min();

        for (const std::string& clip : clips)
        {
            std::string lowered = Lower(clip);

            // Prefixo do Mixamo ("Armature|mixamo.com|Layer0", "rig|Walk").
            const size_t bar = lowered.find_last_of('|');
            if (bar != std::string::npos && bar + 1 < lowered.size()) lowered = lowered.substr(bar + 1);

            for (size_t w = 0; w < words.size(); ++w)
            {
                const size_t at = lowered.find(words[w]);
                if (at == std::string::npos) continue;

                // Palavra certa + nome curto + sem palavra que estraga.
                int score = 100 - static_cast<int>(w) * 5 - static_cast<int>(lowered.size() - words[w].size());
                if (Spoils(lowered, role)) score -= 60;
                if (lowered == words[w]) score += 20;
                // "Run" dentro de "RunJump" e parecidos: o outro papel tambem aparece.
                if (role == SmartRole::Run && lowered.find("jump") != std::string::npos) score -= 40;
                if (role == SmartRole::Walk && lowered.find("run") != std::string::npos) score -= 40;

                if (score > bestScore)
                {
                    bestScore = score;
                    best = clip;
                }

                break;
            }
        }

        return bestScore > 0 ? best : std::string();
    }

    std::string UniqueObjectName(const Vertex::Scene& scene, const std::string& base)
    {
        const std::string clean = base.empty() ? std::string("Objeto") : base;
        auto taken = [&scene](const std::string& name)
        {
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const Vertex::GameObject* object = scene.GetGameObject(i);
                if (object && name == object->GetName()) return true;
            }

            return false;
        };

        if (!taken(clean))
        {
            return clean;
        }

        for (int i = 2; i < 10000; ++i)
        {
            const std::string candidate = clean + " " + std::to_string(i);
            if (!taken(candidate)) return candidate;
        }

        return clean;
    }

    SmartAnalysis AnalyzeObject(const Vertex::Scene& scene, const Vertex::GameObject& object)
    {
        SmartAnalysis analysis;
        analysis.name = object.GetName();

        Vertex::Vector3 lo(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
        Vertex::Vector3 hi = lo * -1.0f;
        const Vertex::GameObject* animated = object.HasAnimator() ? &object : nullptr;

        auto include = [&](const Vertex::GameObject& part)
        {
            const Vertex::Mesh* mesh = part.GetMesh();

            if (!mesh || mesh->GetVertexCount() == 0)
            {
                return;
            }

            analysis.hasMesh = true;
            const Vertex::Matrix4 world = part.GetWorldMatrix();

            for (const auto& vertex : mesh->GetVertices())
            {
                const Vertex::Vector3 p = world.TransformPoint(vertex.position);
                lo = Vertex::Vector3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
                hi = Vertex::Vector3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
            }
        };

        include(object);

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* part = scene.GetGameObject(i);

            if (part && IsDescendant(part, &object))
            {
                include(*part);
                if (!animated && part->HasAnimator()) animated = part;
                if (part->FindMechanic("Controle de Personagem")) analysis.alreadyPlayable = true;
            }
        }

        if (!analysis.hasMesh)
        {
            return analysis;   // vazio, luz, camera: nada para sugerir
        }

        analysis.valid = true;
        analysis.boundsMin = lo;
        analysis.boundsMax = hi;
        analysis.height = hi.y - lo.y;
        analysis.width = std::max(hi.x - lo.x, hi.z - lo.z);
        analysis.alreadyPlayable = analysis.alreadyPlayable || object.FindMechanic("Controle de Personagem") != nullptr ||
                                   (object.GetParent() && object.GetParent()->GetBody().type == Vertex::BodyType::Character);

        if (animated && animated->GetAnimator().GetData())
        {
            const Vertex::AnimationSet* data = animated->GetAnimator().GetData();
            analysis.animatedName = animated->GetName();
            analysis.hasSkeleton = !data->skeleton.joints.empty();

            for (const Vertex::AnimationClip& clip : data->clips)
            {
                analysis.clips.push_back(clip.name);
            }
        }

        for (int r = 0; r < static_cast<int>(SmartRole::Count); ++r)
        {
            analysis.roles[r] = MatchClip(analysis.clips, static_cast<SmartRole>(r));
            if (!analysis.roles[r].empty()) ++analysis.mappedRoles;
        }

        // Ja montado (veiculo, porta, coletavel)?
        const Vertex::GameObject* parent = object.GetParent();
        analysis.alreadySetUp = object.HasVehicle() || object.FindMechanic("Porta") || object.FindMechanic("Coletável") ||
                                (parent && (parent->HasVehicle() || parent->FindMechanic("Porta")));

        if (analysis.alreadyPlayable || analysis.alreadySetUp)
        {
            return analysis;   // ja configurado: nao sugere de novo
        }

        const std::string lowerName = Lower(analysis.name);

        // ---- Rodas: nome ou forma (cilindro em pe, nos cantos de baixo) ----
        {
            struct Candidate { std::uint64_t id; std::string name; Vertex::Vector3 center; bool named; };
            std::vector<Candidate> wheels;

            auto consider = [&](const Vertex::GameObject& part)
            {
                Vertex::Vector3 plo, phi;
                if (!WorldBox(part, plo, phi)) return;

                float e[3] = { phi.x - plo.x, phi.y - plo.y, phi.z - plo.z };
                std::sort(e, e + 3);
                const std::string lowered = Lower(part.GetName());
                const bool named = HasWord(lowered, { "wheel", "roda", "pneu", "tire", "tyre" });
                const bool round = e[2] > 1e-4f && e[1] / e[2] > 0.8f && e[0] < e[1] * 0.75f;
                const bool low = plo.y <= analysis.boundsMin.y + analysis.height * 0.2f;
                const bool small = e[2] < analysis.width * 0.5f;

                if (named || (round && low && small && &part != &object))
                {
                    wheels.push_back({ part.GetId(), part.GetName(), (plo + phi) * 0.5f, named });
                }
            };

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const Vertex::GameObject* part = scene.GetGameObject(i);
                if (part && IsDescendant(part, &object)) consider(*part);
            }

            // Mais de 4: os nomeados primeiro; depois os mais nos cantos.
            if (wheels.size() > 4)
            {
                const Vertex::Vector3 mid = (analysis.boundsMin + analysis.boundsMax) * 0.5f;
                std::stable_sort(wheels.begin(), wheels.end(), [&](const Candidate& a, const Candidate& b)
                {
                    if (a.named != b.named) return a.named;
                    const float da = std::fabs(a.center.x - mid.x) + std::fabs(a.center.z - mid.z);
                    const float db = std::fabs(b.center.x - mid.x) + std::fabs(b.center.z - mid.z);
                    return da > db;
                });
                wheels.resize(4);
            }

            for (const Candidate& wheel : wheels)
            {
                analysis.wheelIds.push_back(wheel.id);
                analysis.wheelNames.push_back(wheel.name);
            }

            // Frente: no eixo comprido (+ por padrao; da para trocar nas opcoes).
            const float lengthX = analysis.boundsMax.x - analysis.boundsMin.x;
            const float lengthZ = analysis.boundsMax.z - analysis.boundsMin.z;
            analysis.frontAxis = lengthX > lengthZ * 1.15f ? 2 : 0;
        }

        // ---- Porta: nome ou placa fina e alta ----
        {
            const float lengthX = analysis.boundsMax.x - analysis.boundsMin.x;
            const float lengthZ = analysis.boundsMax.z - analysis.boundsMin.z;
            const float longSide = std::max(lengthX, lengthZ);
            const float thin = std::min(lengthX, lengthZ);
            const bool named = HasWord(lowerName, { "door", "porta", "gate", "portao", "portão" });
            const bool slab = analysis.height >= 1.0f && thin < longSide * 0.25f && analysis.height >= longSide * 0.8f && !analysis.hasSkeleton;
            analysis.looksDoor = named || slab;
            analysis.doorLongAxis = lengthX >= lengthZ ? 0 : 2;
        }

        // ---- Coletavel: nome ou objeto pequeno ----
        {
            struct ItemWord { const char* word; const char* item; const char* category; };
            static const ItemWord words[] = {
                { "coin", "Moeda", "Moeda" }, { "moeda", "Moeda", "Moeda" }, { "gold", "Ouro", "Moeda" }, { "ouro", "Ouro", "Moeda" },
                { "key", "Chave", "Chave" }, { "chave", "Chave", "Chave" },
                { "potion", "Poção", "Consumível" }, { "poção", "Poção", "Consumível" }, { "pocao", "Poção", "Consumível" },
                { "health", "Vida", "Consumível" }, { "heart", "Coração", "Consumível" }, { "coracao", "Coração", "Consumível" },
                { "gem", "Gema", "Item" }, { "jewel", "Joia", "Item" }, { "joia", "Joia", "Item" }, { "diamond", "Diamante", "Item" },
                { "star", "Estrela", "Item" }, { "estrela", "Estrela", "Item" }, { "ammo", "Munição", "Consumível" }, { "pickup", "Item", "Item" },
            };

            for (const ItemWord& w : words)
            {
                if (lowerName.find(w.word) != std::string::npos)
                {
                    analysis.itemName = w.item;
                    analysis.itemCategory = w.category;
                    break;
                }
            }

            const float largest = std::max(analysis.height, analysis.width);
            const bool small = largest <= 0.8f && !analysis.hasSkeleton;
            analysis.looksCollectible = !analysis.itemName.empty() || small;

            if (analysis.itemName.empty())
            {
                // Nome do objeto vira o nome do item ("cristal_azul" -> "Cristal azul").
                std::string item = analysis.name;
                std::replace(item.begin(), item.end(), '_', ' ');
                if (!item.empty()) item[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(item[0])));
                analysis.itemName = item.empty() ? std::string("Item") : item;
                analysis.itemCategory = "Item";
            }
        }

        // ---- Sugestoes ----
        const bool humanSized = analysis.height >= 0.4f && analysis.height <= 4.0f && analysis.width <= analysis.height * 1.6f;
        const std::string lowered = Lower(analysis.name);
        const bool enemyName = lowered.find("enemy") != std::string::npos || lowered.find("inimigo") != std::string::npos ||
                               lowered.find("zombie") != std::string::npos || lowered.find("zumbi") != std::string::npos ||
                               lowered.find("monster") != std::string::npos || lowered.find("monstro") != std::string::npos ||
                               lowered.find("orc") != std::string::npos || lowered.find("goblin") != std::string::npos ||
                               lowered.find("skeleton") != std::string::npos || lowered.find("esqueleto") != std::string::npos;

        // Personagem: tamanho de gente (que nao seja uma porta nem um veiculo) ou esqueleto.
        if ((humanSized && !analysis.looksDoor && analysis.wheelIds.size() != 4) || analysis.hasSkeleton)
        {
            SmartSuggestion player;
            player.profile = SmartProfile::PlayableCharacter;
            player.label = "Criar Personagem Jogável";
            player.score = 30;

            if (analysis.hasSkeleton)
            {
                player.score += 35;
                player.reasons.push_back("modelo com esqueleto (" + std::to_string(analysis.clips.size()) + " animações)");
            }

            if (analysis.mappedRoles > 0)
            {
                player.score += std::min(25, analysis.mappedRoles * 6);
                std::string found;
                for (int r = 0; r < static_cast<int>(SmartRole::Count); ++r)
                {
                    if (analysis.roles[r].empty()) continue;
                    found += (found.empty() ? "" : ", ") + std::string(SmartRoleName(static_cast<SmartRole>(r))) + " = " + analysis.roles[r];
                }
                player.reasons.push_back("animações reconhecidas: " + found);
            }

            if (humanSized)
            {
                player.score += 10;
                char size[96];
                std::snprintf(size, sizeof(size), "tamanho de personagem (%.2f m de altura)", analysis.height);
                player.reasons.push_back(size);
            }

            if (enemyName) player.score -= 20;
            player.score = std::clamp(player.score, 0, 100);
            analysis.suggestions.push_back(player);

            SmartSuggestion enemy;
            enemy.profile = SmartProfile::Enemy;
            enemy.label = "Criar Inimigo";
            enemy.score = std::clamp(player.score - (enemyName ? -30 : 15), 0, 100);
            enemy.reasons = player.reasons;
            if (enemyName) enemy.reasons.insert(enemy.reasons.begin(), "o nome parece de inimigo (" + analysis.name + ")");
            analysis.suggestions.push_back(enemy);
        }

        if (analysis.wheelIds.size() == 4)
        {
            SmartSuggestion vehicle;
            vehicle.profile = SmartProfile::Vehicle;
            vehicle.label = "Criar Veículo";
            vehicle.score = 85;
            std::string names;
            for (const std::string& n : analysis.wheelNames) names += (names.empty() ? "" : ", ") + n;
            vehicle.reasons.push_back("4 rodas: " + names);
            char size[96];
            std::snprintf(size, sizeof(size), "%.1f m de comprimento", std::max(analysis.boundsMax.x - analysis.boundsMin.x, analysis.boundsMax.z - analysis.boundsMin.z));
            vehicle.reasons.push_back(size);
            analysis.suggestions.push_back(vehicle);
        }

        if (analysis.looksDoor && analysis.wheelIds.size() != 4)
        {
            SmartSuggestion door;
            door.profile = SmartProfile::Door;
            door.label = "Criar Porta";
            const bool named = HasWord(lowerName, { "door", "porta", "gate", "portao", "portão" });
            door.score = named ? 82 : 60;
            if (named) door.reasons.push_back("o nome parece de porta (" + analysis.name + ")");
            char size[120];
            std::snprintf(size, sizeof(size), "placa de %.2f x %.2f m", std::max(analysis.boundsMax.x - analysis.boundsMin.x, analysis.boundsMax.z - analysis.boundsMin.z),
                          analysis.height);
            door.reasons.push_back(size);
            analysis.suggestions.push_back(door);
        }

        if (analysis.looksCollectible && analysis.wheelIds.size() != 4)
        {
            SmartSuggestion item;
            item.profile = SmartProfile::Collectible;
            item.label = "Criar Coletável";
            const bool named = analysis.itemCategory != "Item" || analysis.itemName == "Item";
            item.score = named ? 78 : 50;
            item.reasons.push_back("vira o item \"" + analysis.itemName + "\" (" + analysis.itemCategory + ")");
            char size[96];
            std::snprintf(size, sizeof(size), "pequeno (%.2f m)", std::max(analysis.height, analysis.width));
            item.reasons.push_back(size);
            analysis.suggestions.push_back(item);
        }

        std::stable_sort(analysis.suggestions.begin(), analysis.suggestions.end(),
                         [](const SmartSuggestion& a, const SmartSuggestion& b) { return a.score > b.score; });
        return analysis;
    }

    Vertex::Vector3 EulerFromMatrix(const Vertex::Matrix4& r)
    {
        // R = Ry * Rx * Rz (a ordem do Transform). R[linha][coluna] = m[coluna * 4 + linha].
        const float r12 = r.m[9];
        const float x = std::asin(std::clamp(-r12, -1.0f, 1.0f));
        float y = 0.0f;
        float z = 0.0f;

        if (std::fabs(r12) < 0.9999f)
        {
            y = std::atan2(r.m[8], r.m[10]);
            z = std::atan2(r.m[1], r.m[5]);
        }
        else
        {
            // Trava (olhando reto para cima/baixo): junta Y e Z.
            y = std::atan2(-r.m[2], r.m[0]);
        }

        return Vertex::Vector3(x, y, z);
    }

    VehicleOptions DefaultVehicleOptions(const SmartAnalysis& analysis)
    {
        VehicleOptions options;
        options.frontAxis = analysis.frontAxis;
        const float length = std::max(analysis.boundsMax.x - analysis.boundsMin.x, analysis.boundsMax.z - analysis.boundsMin.z);
        const float scale = std::clamp(length / 4.0f, 0.3f, 4.0f);   // carro comum ~4 m
        options.mass = std::round(1200.0f * scale * scale);
        options.enginePower = std::round(600.0f * scale * scale);
        options.cameraDistance = std::clamp(length * 1.8f, 3.0f, 40.0f);
        options.suspension = std::clamp(0.35f * scale, 0.1f, 1.2f);
        return options;
    }

    DoorOptions DefaultDoorOptions(const SmartAnalysis&)
    {
        return DoorOptions();
    }

    CollectibleOptions DefaultCollectibleOptions(const SmartAnalysis& analysis)
    {
        CollectibleOptions options;
        options.item = analysis.itemName.empty() ? std::string("Moeda") : analysis.itemName;
        options.category = analysis.itemCategory.empty() ? std::string("Item") : analysis.itemCategory;
        options.radius = std::clamp(std::max(analysis.width, analysis.height) * 1.5f, 0.6f, 5.0f);
        options.bob = std::clamp(analysis.height * 0.25f, 0.0f, 0.5f);
        return options;
    }

    PlayableOptions DefaultPlayableOptions(const SmartAnalysis& analysis)
    {
        PlayableOptions options;
        options.capsuleHeight = analysis.valid ? std::max(0.3f, analysis.height) : 1.8f;
        options.capsuleRadius = std::clamp(std::min(analysis.width * 0.35f, options.capsuleHeight * 0.25f), 0.1f, 1.5f);

        // Velocidades acompanham o tamanho (um gigante anda mais por passo).
        const float scale = std::clamp(options.capsuleHeight / 1.8f, 0.4f, 3.0f);
        options.speed = 4.0f * scale;
        options.runSpeed = 7.0f * scale;
        options.jumpHeight = 1.2f * scale;
        options.cameraDistance = std::clamp(options.capsuleHeight * 3.3f, 2.5f, 30.0f);

        for (int r = 0; r < static_cast<int>(SmartRole::Count); ++r) options.roles[r] = analysis.roles[r];
        return options;
    }

    EnemyOptions DefaultEnemyOptions(const SmartAnalysis& analysis)
    {
        EnemyOptions options;
        options.capsuleHeight = analysis.valid ? std::max(0.3f, analysis.height) : 1.8f;
        options.capsuleRadius = std::clamp(std::min(analysis.width * 0.35f, options.capsuleHeight * 0.25f), 0.1f, 1.5f);
        const float scale = std::clamp(options.capsuleHeight / 1.8f, 0.4f, 3.0f);
        options.patrolSpeed = 2.0f * scale;
        options.chaseSpeed = 4.5f * scale;
        options.name = "Inimigo";

        for (int r = 0; r < static_cast<int>(SmartRole::Count); ++r) options.roles[r] = analysis.roles[r];
        return options;
    }

    Vertex::GameObject* ApplyPlayableCharacter(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                               const PlayableOptions& options, std::vector<std::string>* report)
    {
        Vertex::GameObject* root = BuildRig(scene, model, analysis, options.name, options.capsuleRadius, options.capsuleHeight, options.modelFacesPlusZ);

        if (!root)
        {
            return nullptr;
        }

        auto note = [report](const std::string& text) { if (report) report->push_back(text); };
        char line[160];
        std::snprintf(line, sizeof(line), "Cápsula %.2f m x raio %.2f m com corpo Character (sobe degraus de %.2f m)", options.capsuleHeight,
                      options.capsuleRadius, root->GetBody().stepHeight);
        note(line);
        note("Modelo \"" + std::string(model.GetName()) + "\" dentro de \"" + std::string(root->GetName()) + "\"");

        // Controle (anda, corre, pula, ataca, anima).
        root->GetMechanics().push_back(Vertex::Mechanic::Make("Controle de Personagem", ControlScript));
        Vertex::Mechanic& control = root->GetMechanics().back();
        control.params["velocidade"] = options.speed;
        control.params["correr"] = options.runSpeed;
        control.params["pulo"] = options.jumpHeight;
        control.params["atacar"] = options.canAttack;
        SetRoles(control, options.roles, true);
        note("Controle de Personagem (WASD, Shift corre, Espaço pula" + std::string(options.canAttack ? ", clique ataca)" : ")"));

        int linked = 0;
        for (int r = 0; r < static_cast<int>(SmartRole::Count); ++r) if (!options.roles[r].empty()) ++linked;
        if (linked > 0) note(std::to_string(linked) + " animações ligadas");
        EnableMovement(scene, *root, options.roles, true, report);

        if (options.addHealth)
        {
            Vertex::HealthSettings health;
            health.maxHealth = std::max(1.0f, options.maxHealth);
            health.team = 1;
            root->AddHealth(health);
            note("Vida " + std::to_string(static_cast<int>(health.maxHealth)) + " (time 1)");

            if (options.addHealthBar)
            {
                root->GetMechanics().push_back(Vertex::Mechanic::Make("Barra de vida", HealthBarScript));
                root->GetMechanics().back().params["onde"] = std::string("canto da tela");
                root->GetMechanics().back().params["texto"] = std::string(root->GetName());
            }
        }

        if (options.addInventory)
        {
            AddMechanic(*root, "Inventário", InventoryScript);
            note("Inventário (pega itens, abre portas com chave)");
        }

        // Camera: reaproveita a que ja existe na cena (mecanica ou script antigo); senao cria uma.
        if (options.addCamera)
        {
            FollowCamera(scene, *root, options.cameraDistance, options.capsuleHeight * 0.3f, report);
        }

        return root;
    }

    Vertex::GameObject* ApplyEnemy(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis, const EnemyOptions& options,
                                   std::vector<std::string>* report)
    {
        Vertex::GameObject* root = BuildRig(scene, model, analysis, options.name, options.capsuleRadius, options.capsuleHeight, options.modelFacesPlusZ);

        if (!root)
        {
            return nullptr;
        }

        auto note = [report](const std::string& text) { if (report) report->push_back(text); };

        Vertex::HealthSettings health;
        health.maxHealth = std::max(1.0f, options.maxHealth);
        health.team = options.team;
        root->AddHealth(health);

        Vertex::NavAgentSettings agent;
        agent.speed = options.patrolSpeed;
        root->AddNavAgent(agent);

        root->GetMechanics().push_back(Vertex::Mechanic::Make("Inimigo", EnemyScript));
        Vertex::Mechanic& enemy = root->GetMechanics().back();
        enemy.params["velocidadePatrulha"] = options.patrolSpeed;
        enemy.params["velocidadePerseguir"] = options.chaseSpeed;
        enemy.params["visao"] = options.sight;
        enemy.params["dano"] = options.damage;
        enemy.params["alturaOlhos"] = options.capsuleHeight * 0.35f;
        enemy.params["alcance"] = std::max(1.2f, options.capsuleRadius * 2.0f + 0.9f);
        SetRoles(enemy, options.roles, false);
        EnableMovement(scene, *root, options.roles, false, report);

        if (options.addHealthBar)
        {
            root->GetMechanics().push_back(Vertex::Mechanic::Make("Barra de vida", HealthBarScript));
            root->GetMechanics().back().params["altura"] = options.capsuleHeight * 0.65f;
        }

        char line[160];
        std::snprintf(line, sizeof(line), "Cápsula %.2f m com corpo Character, Agente de navegação, Vida %.0f (time %d)", options.capsuleHeight,
                      health.maxHealth, health.team);
        note(line);
        note("Inimigo: patrulha, persegue o jogador quando vê (" + std::to_string(static_cast<int>(options.sight)) + " m) e ataca");
        return root;
    }

    // =====================================================================
    // Veiculo
    // =====================================================================

    Vertex::GameObject* ApplyVehicle(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis, const VehicleOptions& options,
                                     std::vector<std::string>* report)
    {
        if (!analysis.valid || analysis.wheelIds.size() != 4)
        {
            return nullptr;
        }

        auto note = [report](const std::string& text) { if (report) report->push_back(text); };

        // 1) Gira o modelo para a frente ficar em +Z (a frente da fisica do veiculo).
        const float turns[] = { 0.0f, Pi, -Pi * 0.5f, Pi * 0.5f };
        model.GetTransform().rotation.y += turns[std::clamp(options.frontAxis, 0, 3)];

        // 2) Caixas no mundo, ja girado: rodas e o resto (corpo).
        std::vector<PartBox> parts = MeshParts(scene, model);
        std::vector<PartBox> wheels;
        Vertex::Vector3 bodyLo(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
        Vertex::Vector3 bodyHi = bodyLo * -1.0f;

        for (const PartBox& part : parts)
        {
            if (std::find(analysis.wheelIds.begin(), analysis.wheelIds.end(), part.object->GetId()) != analysis.wheelIds.end())
            {
                wheels.push_back(part);
                continue;
            }

            bodyLo = Vertex::Vector3(std::min(bodyLo.x, part.lo.x), std::min(bodyLo.y, part.lo.y), std::min(bodyLo.z, part.lo.z));
            bodyHi = Vertex::Vector3(std::max(bodyHi.x, part.hi.x), std::max(bodyHi.y, part.hi.y), std::max(bodyHi.z, part.hi.z));
        }

        if (wheels.size() != 4 || bodyHi.x < bodyLo.x)
        {
            model.GetTransform().rotation.y -= turns[std::clamp(options.frontAxis, 0, 3)];
            return nullptr;
        }

        // Raio e largura das rodas (o eixo das rodas e o X depois do giro).
        float radius = 0.0f;
        float width = 0.0f;
        float wheelBottom = std::numeric_limits<float>::max();
        float wheelCenterY = 0.0f;

        for (const PartBox& wheel : wheels)
        {
            radius += std::max(wheel.hi.y - wheel.lo.y, wheel.hi.z - wheel.lo.z) * 0.125f;   // media dos diametros / 2
            width += (wheel.hi.x - wheel.lo.x) * 0.25f;
            wheelBottom = std::min(wheelBottom, wheel.lo.y);
            wheelCenterY += (wheel.lo.y + wheel.hi.y) * 0.125f;
        }

        // Corpo: um pouco acima do chao (a roda que encosta, nao a lataria).
        bodyLo.y = std::max(bodyLo.y, wheelCenterY - radius * 0.3f);
        bodyLo.x = std::min(bodyLo.x, bodyHi.x - 0.1f);

        // 3) Objeto do veiculo no centro do corpo; o modelo vai dentro.
        const Vertex::Vector3 center = (bodyLo + bodyHi) * 0.5f;
        const Vertex::Vector3 half = (bodyHi - bodyLo) * 0.5f;
        Vertex::GameObject& root = scene.CreateGameObject(UniqueObjectName(scene, options.name).c_str());
        root.GetTransform().SetPosition(center);
        const Vertex::Vector3 modelWorld = model.GetWorldPosition();
        model.SetParent(&root);
        model.GetTransform().position = modelWorld - center;

        root.SetBoxCollider(Vertex::Vector3(std::max(half.x, 0.05f), std::max(half.y, 0.05f), std::max(half.z, 0.05f)));
        root.SetBodyType(Vertex::BodyType::Dynamic);
        root.GetBody().mass = std::max(50.0f, options.mass);

        // 4) Cada roda dentro de um pivo (o eixo Y do pivo e o eixo da roda):
        //    a fisica gira e esterça o pivo, e a roda do modelo vai junto.
        //    Ordem: dianteira esquerda, dianteira direita, traseira esquerda, traseira direita
        //    (frente = +Z, esquerda = +X).
        std::sort(wheels.begin(), wheels.end(), [](const PartBox& a, const PartBox& b) { return (a.lo.z + a.hi.z) > (b.lo.z + b.hi.z); });
        if ((wheels[0].lo.x + wheels[0].hi.x) < (wheels[1].lo.x + wheels[1].hi.x)) std::swap(wheels[0], wheels[1]);
        if ((wheels[2].lo.x + wheels[2].hi.x) < (wheels[3].lo.x + wheels[3].hi.x)) std::swap(wheels[2], wheels[3]);

        const char* labels[] = { "Roda FE", "Roda FD", "Roda TE", "Roda TD" };
        Vertex::VehicleSettings vehicle;
        vehicle.wheelRadius = std::max(0.05f, radius);
        vehicle.wheelWidth = std::max(0.02f, width);
        vehicle.suspensionLength = options.suspension;
        vehicle.engineTorque = options.enginePower;
        vehicle.maxSteerAngle = options.maxSteer;
        vehicle.fourWheelDrive = options.fourWheelDrive;
        vehicle.brakeTorque = std::max(500.0f, options.mass * 1.6f);

        for (int i = 0; i < 4; ++i)
        {
            const PartBox& wheel = wheels[static_cast<size_t>(i)];
            const Vertex::Vector3 wheelCenter = (wheel.lo + wheel.hi) * 0.5f;
            const Vertex::Matrix4 partWorld = wheel.object->GetWorldMatrix();   // antes de mudar de pai

            Vertex::GameObject& pivot = scene.CreateGameObject(UniqueObjectName(scene, labels[i]).c_str());
            pivot.SetParent(&root);
            pivot.GetTransform().position = wheelCenter - center;
            pivot.GetTransform().rotation = Vertex::Vector3(0.0f, 0.0f, -Pi * 0.5f);   // Y do pivo no eixo X (como a fisica deixa)

            // A roda do modelo fica onde estava, agora dentro do pivo.
            wheel.object->SetParent(&pivot);
            const Vertex::Matrix4 pivotWorld = root.GetWorldMatrix() * pivot.GetTransform().GetMatrix();
            SetLocalFromMatrix(*wheel.object, pivotWorld.Inverse() * partWorld);

            vehicle.wheelObjects.push_back(pivot.GetName());
            vehicle.wheelPositions.push_back(pivot.GetTransform().position + Vertex::Vector3(0.0f, 0.05f + options.suspension * 0.5f, 0.0f));
        }

        root.SetVehicle(vehicle);
        StripColliders(scene, model);

        root.GetMechanics().push_back(Vertex::Mechanic::Make("Controle de Veículo", VehicleScript));
        root.GetMechanics().back().params["velocimetro"] = options.showSpeedometer;

        char line[200];
        std::snprintf(line, sizeof(line), "Corpo dinâmico %.0f kg com caixa %.2f x %.2f x %.2f m", root.GetBody().mass, half.x * 2.0f, half.y * 2.0f, half.z * 2.0f);
        note(line);
        std::snprintf(line, sizeof(line), "4 rodas (raio %.2f m, largura %.2f m) giradas e esterçadas pela física", vehicle.wheelRadius, vehicle.wheelWidth);
        note(line);
        note("Controle de Veículo (W/S acelera e ré, A/D vira, Espaço freio de mão, R desvira)");

        if (options.addCamera)
        {
            FollowCamera(scene, root, options.cameraDistance, half.y, report);
        }

        return &root;
    }

    // =====================================================================
    // Porta
    // =====================================================================

    Vertex::GameObject* ApplyDoor(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis, const DoorOptions& options,
                                  std::vector<std::string>* report)
    {
        if (!analysis.valid)
        {
            return nullptr;
        }

        auto note = [report](const std::string& text) { if (report) report->push_back(text); };
        const Vertex::Vector3 lo = analysis.boundsMin;
        const Vertex::Vector3 hi = analysis.boundsMax;
        const Vertex::Vector3 middle = (lo + hi) * 0.5f;

        // Dobradica numa ponta do lado comprido, no meio da espessura, no chao da porta.
        Vertex::Vector3 hinge(middle.x, lo.y, middle.z);

        if (analysis.doorLongAxis == 0) hinge.x = options.hingeSide == 0 ? lo.x : hi.x;
        else hinge.z = options.hingeSide == 0 ? lo.z : hi.z;

        Vertex::GameObject& pivot = scene.CreateGameObject(UniqueObjectName(scene, options.name).c_str());
        pivot.GetTransform().SetPosition(hinge);
        const Vertex::Vector3 modelWorld = model.GetWorldPosition();
        model.SetParent(&pivot);
        model.GetTransform().position = modelWorld - hinge;
        StripColliders(scene, model);

        // Colisor no pivo, deslocado ate a porta: gira junto (vira Kinematic no Play).
        const Vertex::Vector3 half = (hi - lo) * 0.5f;
        pivot.SetBoxCollider(Vertex::Vector3(std::max(half.x, 0.02f), std::max(half.y, 0.02f), std::max(half.z, 0.02f)), middle - hinge);

        const float width = std::max(hi.x - lo.x, hi.z - lo.z);

        if (options.interact)
        {
            pivot.GetMechanics().push_back(Vertex::Mechanic::Make("Interagível", InteractScript));
            pivot.GetMechanics().back().params["distancia"] = std::max(2.0f, width * 1.4f);
        }

        pivot.GetMechanics().push_back(Vertex::Mechanic::Make("Porta", DoorScript));
        Vertex::Mechanic& door = pivot.GetMechanics().back();
        // A porta abre para o lado oposto ao da dobradica (gira para fora de quem esta na frente).
        door.params["angulo"] = options.hingeSide == 0 ? options.angle : -options.angle;
        door.params["tempo"] = options.time;
        door.params["abrirAoInteragir"] = options.interact;
        door.params["trancada"] = options.locked;
        door.params["chave"] = options.key;
        door.params["gastarChave"] = options.consumeKey;
        door.params["fecharSozinha"] = options.autoClose;

        char line[200];
        std::snprintf(line, sizeof(line), "Dobradiça na ponta %s%s (a porta gira na ponta, não no meio)", options.hingeSide == 0 ? "-" : "+",
                      analysis.doorLongAxis == 0 ? "X" : "Z");
        note(line);
        note("Colisor que acompanha a porta ao abrir");
        note(std::string(options.interact ? "Interagível (tecla E) + " : "") + "Porta" +
             (options.key.empty() ? std::string() : " (exige \"" + options.key + "\")") + (options.locked ? ", começa trancada" : ""));
        return &pivot;
    }

    // =====================================================================
    // Coletavel
    // =====================================================================

    Vertex::GameObject* ApplyCollectible(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                         const CollectibleOptions& options, std::vector<std::string>* report)
    {
        if (!analysis.valid || model.FindMechanic("Coletável"))
        {
            return nullptr;
        }

        auto note = [report](const std::string& text) { if (report) report->push_back(text); };
        StripColliders(scene, model);   // pegar e pelo raio; colisor so atrapalharia o caminho

        if (model.GetBody().type != Vertex::BodyType::Static)
        {
            model.SetBodyType(Vertex::BodyType::Static);
        }

        model.GetMechanics().push_back(Vertex::Mechanic::Make("Coletável", CollectibleScript));
        Vertex::Mechanic& item = model.GetMechanics().back();
        item.params["item"] = options.item;
        item.params["categoria"] = options.category;
        item.params["quantidade"] = static_cast<float>(std::max(1, options.amount));
        item.params["raio"] = options.radius;
        item.params["girar"] = options.spin;
        item.params["flutuar"] = options.bob;

        note("Coletável: \"" + options.item + "\" x" + std::to_string(std::max(1, options.amount)) + " (" + options.category + ")");
        char line[120];
        std::snprintf(line, sizeof(line), "Pega a %.1f m, gira e flutua; vai para o Inventário de quem encosta", options.radius);
        note(line);
        return &model;
    }
}
