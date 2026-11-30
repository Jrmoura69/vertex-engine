#include "ScriptSystem.h"
#include "../Renderer/SkyModel.h"
#include "Reactions.h"
#include "../Scenes/Tween.h"

#include "../Audio/AudioSystem.h"
#include "../Core/AssetCache.h"
#include "../Core/FileSystem.h"
#include "../Input/Input.h"
#include "../Math/Matrix4.h"
#include "../Physics/PhysicsTypes.h"
#include "../Renderer/Camera.h"
#include "../Scenes/GameObject.h"
#include "../Scenes/Scene.h"
#include "../Scenes/SceneSerializer.h"
#include "../UI/Font.h"
#include "../UI/UIRenderer.h"
#include "../UI/UIWidgets.h"
#include "../UI/UILayout.h"
#include "../Core/Profiler.h"
#include "VisualScript.h"

// O sol2 imprime erros sozinho por padrao; aqui quem avisa e a engine.
#define SOL_PRINT_ERRORS 0
#define SOL_ALL_SAFETIES_ON 1

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
// Falso alarme do GCC dentro do sol2 (lua_setglobal com nomes curtos).
#pragma GCC diagnostic ignored "-Warray-bounds"
#endif

#include <sol/sol.hpp>
#include <json.hpp>

#include "../Core/FileVersion.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace Vertex
{
    namespace
    {
        constexpr float Pi = 3.14159265358979f;

        float ToDegrees(float radians) { return radians * 180.0f / Pi; }
        float ToRadians(float degrees) { return degrees * Pi / 180.0f; }

        std::string Lower(std::string text)
        {
            for (char& c : text)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            return text;
        }

        fs::path Utf8Path(const std::string& text)
        {
            return fs::path(std::u8string(text.begin(), text.end()));
        }

        std::string FromUtf8Path(const fs::path& path)
        {
            const std::u8string text = path.u8string();
            return std::string(text.begin(), text.end());
        }

        bool FileTime(const std::string& path, fs::file_time_type& out)
        {
            std::error_code error;
            out = fs::last_write_time(Utf8Path(path), error);
            return !error;
        }

        std::string BaseName(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
            const size_t dot = name.find_last_of('.');
            return dot == std::string::npos ? name : name.substr(0, dot);
        }

        bool SameValue(const PropertyValue& a, const PropertyValue& b)
        {
            return a == b;
        }
    }

    // Referencia de um objeto vista pelo Lua. Guarda o ID (nao o
    // ponteiro): se o objeto for destruido, usar a referencia da um erro
    // claro em vez de travar o programa.
    struct ObjectRef
    {
        ScriptSystem::Impl* impl = nullptr;
        std::uint64_t id = 0;
    };

    // A camera da cena vista pelo Lua (Scene.camera).
    struct CameraRef
    {
        ScriptSystem::Impl* impl = nullptr;
    };

    // Movimento suave montado pelo Lua: Suave(obj):Mover(...):Girar(...)
    struct TweenRef
    {
        ScriptSystem::Impl* impl = nullptr;
        int id = 0;
        enum class Target { Object, UI, Camera, Value } target = Target::Object;
        std::uint64_t object = 0;
        std::string name;                 // UI: elemento
        std::shared_ptr<Vector3> value;   // Suave.Valor
        bool join = false;                // proximo passo junto do ultimo
    };

    struct ScriptSystem::Impl
    {
        struct ScriptClass
        {
            std::string path;              // como esta no objeto ("Assets/Scripts/x.lua")
            std::string resolved;          // caminho achado no disco
            sol::table table;
            sol::table meta;               // { __index = table } compartilhada pelas instancias
            fs::file_time_type time{};
            bool loaded = false;
            bool attempted = false;
            std::string error;
            std::vector<ScriptProperty> props;
            bool isMechanic = false;       // tem a tabela 'mechanic' (Gameplay Composer)
            MechanicInfo mechanic;
        };

        struct Instance
        {
            std::uint64_t id = 0;
            ScriptClass* cls = nullptr;
            sol::table self;
            bool started = false;
            bool dead = false;
            std::unordered_set<std::string> broken;          // funcoes desligadas por erro
            std::map<std::string, PropertyValue> pushed;      // ultimo valor de cada prop vindo do objeto
            int mechanic = -1;                                // -1 = script do objeto; >= 0 = indice da mecanica
            std::string mechanicType;
        };

        sol::state lua;
        sol::protected_function traceback;
        Scene* scene = nullptr;
        ScriptServices services;

        std::unordered_map<std::string, std::unique_ptr<ScriptClass>> classes;
        std::vector<std::unique_ptr<Instance>> instances;
        // Instancias de cada objeto: o script (mechanic -1) e as mecanicas.
        std::unordered_map<std::uint64_t, std::vector<Instance*>> byObject;
        std::set<std::pair<std::uint64_t, int>> failedMechanics;
        int emitDepth = 0;
        int damageListener = 0;   // id em Scene::AddDamageListener (0 = nenhum)

        // Chama 'function' em todas as instancias (script + mecanicas) do objeto.
        template <typename Invoke>
        void CallAll(std::uint64_t id, const char* function, Invoke invoke)
        {
            const auto it = byObject.find(id);
            if (it == byObject.end()) return;
            const std::vector<Instance*> targets = it->second;

            for (Instance* instance : targets)
            {
                if (instance->dead) continue;
                StartIfNeeded(*instance);
                if (!instance->started) continue;
                CallWith(*instance, function, invoke);
            }
        }

        // Dano, cura, morte: OnDamage(dano, quem), OnHeal(cura, quem),
        // OnDeath(quem), OnRevive() no alvo e OnKill(alvo) em quem matou.
        void OnDamageEvent(const DamageInfo& info)
        {
            if (!running || !info.target) return;

            const sol::object source = info.source ? RefOrNil(info.source) : sol::make_object(lua, sol::lua_nil);
            const std::uint64_t target = info.target->GetId();

            if (info.revived)
            {
                CallAll(target, "OnRevive", [](sol::protected_function& f, sol::table& self) { return f(self); });
                return;
            }

            const float amount = info.healed ? -info.amount : info.amount;
            CallAll(target, info.healed ? "OnHeal" : "OnDamage",
                    [amount, &source](sol::protected_function& f, sol::table& self) { return f(self, amount, source); });

            if (info.killed)
            {
                CallAll(target, "OnDeath", [&source](sol::protected_function& f, sol::table& self) { return f(self, source); });

                if (info.source && info.source != info.target)
                {
                    const sol::object victim = RefOrNil(info.target);
                    CallAll(info.source->GetId(), "OnKill", [&victim](sol::protected_function& f, sol::table& self) { return f(self, victim); });
                }
            }
        }
        std::unordered_set<std::string> warnedTargets;

        Instance* MainOf(std::uint64_t id) const
        {
            const auto it = byObject.find(id);
            if (it == byObject.end()) return nullptr;
            for (Instance* instance : it->second) if (instance->mechanic == -1 && !instance->dead) return instance;
            return nullptr;
        }

        static constexpr int ReactionsSlot = -2;              // instancia das Reacoes do objeto
        static constexpr int TimelineSlot = -3;               // eventos avisados por uma Linha do Tempo

        // ---- Movimento suave (Suave) ----
        TweenPlayer tweens;
        std::map<std::string, UIElementMotion> uiMotion;      // Suave.UI("nome")

        // ---- Linhas do tempo tocando ----
        struct TimelineState
        {
            float time = 0.0f;
            bool playing = false;
            bool fresh = false;      // acabou de comecar: dispara os quadros da hora 0
        };
        std::map<std::pair<std::uint64_t, int>, TimelineState> timelineStates;
        bool timelinesStarted = false;

        int TimelineIndex(GameObject& object, const sol::optional<std::string>& name)
        {
            std::vector<Timeline>& list = object.GetTimelines();
            if (list.empty()) return -1;
            if (!name || name->empty()) return 0;
            for (size_t i = 0; i < list.size(); ++i) if (list[i].name == *name) return static_cast<int>(i);
            return -1;
        }

        void FireTimelineKeys(GameObject& owner, const Timeline& timeline, float from, float to)
        {
            std::vector<TimelineEval::Trigger> triggers;
            TimelineEval::Triggers(timeline, from, to, triggers);
            const std::uint64_t id = owner.GetId();

            for (const TimelineEval::Trigger& trigger : triggers)
            {
                if (trigger.track->property == TimelineProperty::Sound)
                {
                    if (trigger.key->text.empty() || !services.audio) continue;
                    GameObject* target = TimelineEval::ResolveTarget(*scene, owner, trigger.track->target);
                    const float volume = trigger.key->value.x > 0.0f ? trigger.key->value.x : 1.0f;
                    if (target) services.audio->PlayAt(trigger.key->text, target->GetWorldPosition(), volume, 1.0f);
                    else services.audio->Play(trigger.key->text, volume, 1.0f);
                }
                else if (!trigger.key->text.empty())
                {
                    Emit(id, TimelineSlot, trigger.key->text, sol::make_object(lua, timeline.name));
                    if (!Find(id)) return;
                }
            }
        }

        void UpdateTimelines(float dt)
        {
            if (!timelinesStarted)
            {
                timelinesStarted = true;
                for (size_t i = 0; i < scene->GetGameObjectCount(); ++i)
                {
                    GameObject* object = scene->GetGameObject(i);
                    if (!object) continue;
                    const std::vector<Timeline>& list = object->GetTimelines();
                    for (size_t t = 0; t < list.size(); ++t)
                        if (list[t].playOnStart) timelineStates[{ object->GetId(), static_cast<int>(t) }] = { 0.0f, true, true };
                }
            }

            if (timelineStates.empty()) return;
            std::vector<std::pair<std::uint64_t, int>> keys;
            for (const auto& [key, state] : timelineStates) if (state.playing) keys.push_back(key);

            for (const auto& key : keys)
            {
                GameObject* object = Find(key.first);
                auto stateIt = timelineStates.find(key);
                if (!object || stateIt == timelineStates.end() || key.second >= static_cast<int>(object->GetTimelines().size()))
                {
                    timelineStates.erase(key);
                    continue;
                }
                if (!object->IsActiveInHierarchy()) continue;

                TimelineState& state = stateIt->second;
                const Timeline timeline = object->GetTimelines()[static_cast<size_t>(key.second)];   // copia: eventos podem mexer na lista
                const float length = std::max(timeline.length, 0.01f);
                const float previous = state.fresh ? -1.0f : state.time;
                state.fresh = false;
                state.time += dt * timeline.speed;
                bool finished = false;

                if (state.time >= length)
                {
                    if (timeline.loop)
                    {
                        FireTimelineKeys(*object, timeline, previous, length);
                        while (state.time >= length) state.time -= length;
                        FireTimelineKeys(*object, timeline, -1.0f, state.time);
                    }
                    else
                    {
                        state.time = length;
                        FireTimelineKeys(*object, timeline, previous, length);
                        finished = true;
                    }
                }
                else
                {
                    FireTimelineKeys(*object, timeline, previous, state.time);
                }

                object = Find(key.first);
                if (!object) { timelineStates.erase(key); continue; }
                TimelineEval::Apply(*scene, *object, timeline, state.time);

                if (finished)
                {
                    timelineStates[key].playing = false;
                    Emit(key.first, TimelineSlot, "Terminou", sol::make_object(lua, timeline.name));
                }
            }
        }
        std::unordered_map<std::string, std::string> reactionSources;   // "reactions:..." -> Lua
        std::set<std::string> failedReactions;
        std::string messageText;                              // Game.Message
        float messageTime = 0.0f;
        float messageDuration = 0.0f;

        Instance* ReactionsOf(std::uint64_t id) const
        {
            const auto it = byObject.find(id);
            if (it == byObject.end()) return nullptr;
            for (Instance* instance : it->second) if (instance->mechanic == ReactionsSlot && !instance->dead) return instance;
            return nullptr;
        }

        Instance* MechanicOf(std::uint64_t id, int index) const
        {
            const auto it = byObject.find(id);
            if (it == byObject.end()) return nullptr;
            for (Instance* instance : it->second) if (instance->mechanic == index) return instance;
            return nullptr;
        }

        Instance* MechanicOfType(std::uint64_t id, const std::string& type) const
        {
            const auto it = byObject.find(id);
            if (it == byObject.end()) return nullptr;
            for (Instance* instance : it->second) if (instance->mechanic >= 0 && !instance->dead && instance->mechanicType == type) return instance;
            return nullptr;
        }
        std::unordered_map<std::uint64_t, GameObject*> live;
        std::unordered_set<std::uint64_t> failed;            // objetos cujo script nao abriu

        bool initialized = false;
        bool running = false;
        float time = 0.0f;
        int frame = 0;
        float timeScale = 1.0f;

        // Botoes, sliders... com foco para teclado e controle.
        UIWidgets widgets;

        // Telas de UI (.vui) dos objetos com o componente Tela de UI.
        struct LoadedScreen
        {
            UILayout layout;
            bool ok = false;
        };
        std::unordered_map<std::string, LoadedScreen> screens;
        std::vector<std::pair<std::string, std::string>> uiTexts;   // UI.SetText(nome, texto)
        std::set<std::string> uiClicked;                             // clicados no frame passado (UI.Clicked)
        std::set<std::string> uiClickedNow;
        std::vector<int> audioLoops;                                 // Audio.Loop (param no Stop)

        // Save.Set / Save.Get: os dados do save atual (ficam entre cenas).
        sol::table saveData;

        void BindSave();
        std::string SavePath(const std::string& slot) const;
        float reloadTimer = 0.0f;
        int errorCount = 0;

        std::unordered_map<std::string, SDL_Scancode> keyCache;

        // ------------------------------------------------------------ util

        void RebuildLive()
        {
            live.clear();

            if (!scene)
            {
                return;
            }

            for (size_t i = 0; i < scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = scene->GetGameObject(i);

                if (object)
                {
                    live[object->GetId()] = object;
                }
            }
        }

        GameObject* Find(std::uint64_t id) const
        {
            const auto it = live.find(id);
            return it == live.end() ? nullptr : it->second;
        }

        GameObject& Resolve(const ObjectRef& ref) const
        {
            GameObject* object = Find(ref.id);

            if (!object)
            {
                throw std::runtime_error("o objeto ja foi destruido (use obj:IsValid() para conferir)");
            }

            return *object;
        }

        // Animador do objeto ou, se ele nao tiver, do primeiro filho/neto
        // que tiver (ex.: script no jogador, modelo animado como filho).
        // O proprio objeto ou o primeiro descendente com animador.
        GameObject* AnimatedOf(const ObjectRef& ref)
        {
            GameObject& object = Resolve(ref);

            if (object.HasAnimator())
            {
                return &object;
            }

            for (size_t i = 0; scene && i < scene->GetGameObjectCount(); ++i)
            {
                GameObject* candidate = scene->GetGameObject(i);

                if (!candidate || !candidate->HasAnimator())
                {
                    continue;
                }

                for (GameObject* p = candidate->GetParent(); p; p = p->GetParent())
                {
                    if (p == &object)
                    {
                        return candidate;
                    }
                }
            }

            return nullptr;
        }

        Animator* AnimatorOf(const ObjectRef& ref)
        {
            GameObject* animated = AnimatedOf(ref);
            return animated ? &animated->GetAnimator() : nullptr;
        }

        ObjectRef Ref(const GameObject& object)
        {
            live[object.GetId()] = const_cast<GameObject*>(&object);
            return ObjectRef{ this, object.GetId() };
        }

        sol::object RefOrNil(GameObject* object)
        {
            if (!object)
            {
                return sol::make_object(lua, sol::lua_nil);
            }

            return sol::make_object(lua, Ref(*object));
        }

        void Report(const std::string& message)
        {
            ++errorCount;

            const std::string text = "Erro no script: " + message;

            if (services.onError)
            {
                services.onError(text);
            }
            else
            {
                std::cerr << text << "\n";
            }
        }

        // "arquivo.lua:12: mensagem" + so a parte util da pilha.
        static std::string Clean(const std::string& raw)
        {
            std::istringstream lines(raw);
            std::string first;
            std::getline(lines, first);

            // Mensagem do sol2 para argumento errado: deixa mais clara.
            if (first.find("bad argument into") != std::string::npos)
            {
                first = "argumento faltando ou do tipo errado numa chamada da engine (" + first + ")";
            }

            // Erro vindo do C++ (sem arquivo/linha): pega o primeiro
            // "arquivo:linha" da pilha que nao seja do proprio C++.
            auto hasLocation = [](const std::string& text, size_t& end)
            {
                const size_t colon = text.find(':');

                if (colon == std::string::npos || colon + 1 >= text.size() || !std::isdigit(static_cast<unsigned char>(text[colon + 1])))
                {
                    return false;
                }

                end = text.find(':', colon + 1);
                return end != std::string::npos;
            };

            size_t end = 0;

            if (!hasLocation(first, end))
            {
                std::string line;

                while (std::getline(lines, line))
                {
                    const size_t start = line.find_first_not_of(" \t");

                    if (start == std::string::npos)
                    {
                        continue;
                    }

                    line = line.substr(start);

                    if (line.rfind("[C]", 0) == 0 || line.rfind("stack traceback", 0) == 0)
                    {
                        continue;
                    }

                    if (hasLocation(line, end))
                    {
                        return line.substr(0, end) + ": " + first;
                    }
                }
            }

            return first;
        }

        PropertyValue FromLua(const sol::object& value, bool& ok) const
        {
            ok = true;

            switch (value.get_type())
            {
            case sol::type::boolean: return value.as<bool>();
            case sol::type::number: return static_cast<float>(value.as<double>());
            case sol::type::string: return value.as<std::string>();
            default: break;
            }

            if (value.is<Vector3>())
            {
                return value.as<Vector3>();
            }

            ok = false;
            return 0.0f;
        }

        sol::object ToLua(const PropertyValue& value)
        {
            if (const bool* b = std::get_if<bool>(&value)) return sol::make_object(lua, *b);
            if (const float* f = std::get_if<float>(&value))
            {
                // 3.0 vira 3 (inteiro): "Vidas: " .. vidas mostra "3", nao "3.0".
                if (std::fabs(*f) < 1e9f && std::floor(*f) == *f)
                {
                    return sol::make_object(lua, static_cast<lua_Integer>(*f));
                }

                return sol::make_object(lua, static_cast<double>(*f));
            }
            if (const std::string* s = std::get_if<std::string>(&value)) return sol::make_object(lua, *s);
            return sol::make_object(lua, std::get<Vector3>(value));
        }

        // ---------------------------------------------------------- classes

        bool LoadClass(ScriptClass& cls)
        {
            cls.attempted = true;
            std::string text;

            // Reacoes de um objeto: o Lua vem pronto (traduzido do script visual).
            if (cls.path.rfind("reactions:", 0) == 0)
            {
                const auto source = reactionSources.find(cls.path);
                if (source == reactionSources.end())
                {
                    cls.error = "reações sem código";
                    return false;
                }
                text = source->second;
                cls.resolved = cls.path;
            }
            else if (cls.resolved = FileSystem::ResolvePath(cls.path), !FileSystem::ReadTextFile(cls.resolved, text))
            {
                cls.error = cls.path + ": arquivo nao encontrado";
                return false;
            }

            if (cls.path.rfind("reactions:", 0) != 0) FileTime(cls.resolved, cls.time);

            // Script visual (.vgraph): traduz para Lua e segue igual a um .lua.
            if (cls.path.size() > 7 && cls.path.compare(cls.path.size() - 7, 7, ".vgraph") == 0)
            {
                std::string lua_, error;

                if (!CompileGraphText(text, BaseName(cls.path), lua_, error))
                {
                    cls.error = cls.path + ": " + error;
                    return false;
                }

                text = std::move(lua_);
            }

            // "@caminho" = os erros aparecem como "caminho:linha:".
            sol::load_result chunk = lua.load(text, "@" + cls.path);

            if (!chunk.valid())
            {
                sol::error error = chunk;
                cls.error = Clean(error.what());
                return false;
            }

            sol::protected_function run(chunk.get<sol::protected_function>(), traceback);
            sol::protected_function_result result = run();

            if (!result.valid())
            {
                sol::error error = result;
                cls.error = Clean(error.what());
                return false;
            }

            sol::object value = result.get<sol::object>();

            if (value.get_type() != sol::type::table)
            {
                cls.error = cls.path + ": o script precisa terminar com 'return " + BaseName(cls.path) + "' (uma tabela)";
                return false;
            }

            cls.table = value.as<sol::table>();

            if (!cls.meta.valid())
            {
                cls.meta = lua.create_table();
            }

            cls.meta[sol::meta_function::index] = cls.table;

            // Variaveis do inspetor: props = { nome = valor, ... }
            cls.props.clear();
            sol::object props = cls.table["props"];

            if (props.get_type() == sol::type::table)
            {
                for (const auto& pair : props.as<sol::table>())
                {
                    if (pair.first.get_type() != sol::type::string)
                    {
                        continue;
                    }

                    bool ok = false;
                    const PropertyValue converted = FromLua(pair.second, ok);

                    if (ok)
                    {
                        cls.props.push_back({ pair.first.as<std::string>(), converted });
                    }
                }

                std::sort(cls.props.begin(), cls.props.end(),
                          [](const ScriptProperty& a, const ScriptProperty& b) { return a.name < b.name; });
            }

            // Mecanica do Gameplay Composer: mechanic = { nome, eventos, acoes, parametros }.
            cls.isMechanic = false;
            cls.mechanic = MechanicInfo();
            sol::object mechanic = cls.table["mechanic"];

            if (mechanic.get_type() == sol::type::table)
            {
                cls.isMechanic = true;
                ReadMechanicInfo(cls, mechanic.as<sol::table>());

                // Emit, Find... vem da base (se o script nao tiver metatabela propria).
                if (!cls.table[sol::metatable_key].valid() || cls.table[sol::metatable_key].get_type() == sol::type::lua_nil)
                {
                    sol::table base = lua["__VertexMechanicBase"];
                    sol::table chain = lua.create_table();
                    chain[sol::meta_function::index] = base;
                    cls.table[sol::metatable_key] = chain;
                }
            }

            cls.error.clear();
            cls.loaded = true;
            return true;
        }

        static std::string TextField(const sol::table& table, const char* key, const std::string& fallback)
        {
            sol::object value = table[key];
            return value.get_type() == sol::type::string ? value.as<std::string>() : fallback;
        }

        static float NumberField(const sol::table& table, const char* key, float fallback)
        {
            sol::object value = table[key];
            return value.get_type() == sol::type::number ? static_cast<float>(value.as<double>()) : fallback;
        }

        static std::vector<std::string> StringList(const sol::object& value)
        {
            std::vector<std::string> out;

            if (value.get_type() == sol::type::table)
            {
                const sol::table table = value.as<sol::table>();

                for (size_t i = 1; i <= table.size(); ++i)
                {
                    sol::object item = table[i];
                    if (item.get_type() == sol::type::string) out.push_back(item.as<std::string>());
                }
            }

            return out;
        }

        void ReadMechanicInfo(ScriptClass& cls, const sol::table& m)
        {
            MechanicInfo& info = cls.mechanic;
            info.script = cls.path;
            info.name = TextField(m, "name", BaseName(cls.path));
            info.description = TextField(m, "description", std::string());
            info.category = TextField(m, "category", std::string("Geral"));
            info.icon = TextField(m, "icon", std::string());
            info.events = StringList(m["events"]);
            info.actions = StringList(m["actions"]);

            // params = { { "nome", padrao, label = "...", min = 0, max = 1, opcoes = {...}, tipo = "objeto" }, ... }
            sol::object params = m["params"];

            if (params.get_type() != sol::type::table)
            {
                return;
            }

            const sol::table list = params.as<sol::table>();

            for (size_t i = 1; i <= list.size(); ++i)
            {
                sol::object entry = list[i];

                if (entry.get_type() != sol::type::table)
                {
                    continue;
                }

                const sol::table item = entry.as<sol::table>();
                sol::object name = item[1];
                bool ok = false;
                const PropertyValue value = FromLua(item[2], ok);

                if (name.get_type() != sol::type::string || !ok)
                {
                    Report(cls.path + ": parametro " + std::to_string(i) + " da mecanica precisa de { \"nome\", valor_padrao }");
                    continue;
                }

                MechanicParamInfo param;
                param.name = name.as<std::string>();
                param.value = value;
                param.label = TextField(item, "label", param.name);
                param.hint = TextField(item, "tipo", std::string());
                param.tooltip = TextField(item, "dica", std::string());
                param.min = NumberField(item, "min", 0.0f);
                param.max = NumberField(item, "max", 0.0f);
                param.options = StringList(item["opcoes"]);
                info.params.push_back(param);

                // Os parametros viram campos da instancia (self.distancia), como os props.
                cls.props.push_back({ param.name, param.value });
            }
        }

        ScriptClass* GetClass(const std::string& path)
        {
            auto& slot = classes[path];

            if (!slot)
            {
                slot = std::make_unique<ScriptClass>();
                slot->path = path;
            }

            if (!slot->attempted)
            {
                if (!LoadClass(*slot))
                {
                    Report(slot->error);
                }
            }

            return slot.get();
        }

        // -------------------------------------------------------- instancias

        bool Call(Instance& instance, const char* function)
        {
            return CallWith(instance, function, [](sol::protected_function& f, sol::table& self) { return f(self); });
        }

        template <typename Invoke>
        bool CallWith(Instance& instance, const char* function, Invoke invoke)
        {
            if (instance.broken.count(function))
            {
                return false;
            }

            sol::object value = instance.self[function];

            if (value.get_type() != sol::type::function)
            {
                return true;
            }

            sol::protected_function f(value.as<sol::function>(), traceback);
            sol::protected_function_result result = invoke(f, instance.self);

            if (!result.valid())
            {
                sol::error error = result;
                GameObject* object = Find(instance.id);

                instance.broken.insert(function);

                Report(Clean(error.what()) + "  [em " + function + " de '" +
                       (object ? object->GetName() : "?") + "'; desligado ate salvar o script]");
                return false;
            }

            return true;
        }

        // Valores do inspetor de uma instancia: propriedades do objeto (script)
        // ou parametros da mecanica.
        const std::map<std::string, PropertyValue>* StoredValues(GameObject& object, int mechanic) const
        {
            if (mechanic < 0)
            {
                return &object.GetProperties();
            }

            auto& list = object.GetMechanics();
            return mechanic < static_cast<int>(list.size()) ? &list[static_cast<size_t>(mechanic)].params : nullptr;
        }

        Instance* CreateInstance(GameObject& object, int mechanic = -1, const std::string& reactionsKey = std::string())
        {
            const bool isMechanic = mechanic >= 0;
            const bool isReactions = mechanic == ReactionsSlot;
            const std::string path = isReactions ? reactionsKey : (isMechanic ? object.GetMechanics()[static_cast<size_t>(mechanic)].script : object.GetScript());
            ScriptClass* cls = GetClass(path);

            if (!cls->loaded)
            {
                if (isReactions) failedReactions.insert(reactionsKey);
                else if (isMechanic) failedMechanics.insert({ object.GetId(), mechanic });
                else failed.insert(object.GetId());
                return nullptr;
            }

            auto instance = std::make_unique<Instance>();
            instance->id = object.GetId();
            instance->cls = cls;
            instance->mechanic = mechanic;
            instance->mechanicType = isReactions ? reactionsKey : (isMechanic ? object.GetMechanics()[static_cast<size_t>(mechanic)].type : std::string());
            instance->self = lua.create_table();
            instance->self["object"] = Ref(object);
            instance->self["__vx_object"] = static_cast<double>(object.GetId());
            instance->self["__vx_mechanic"] = mechanic;

            // Valor do inspetor ou o padrao do script.
            const std::map<std::string, PropertyValue>* stored = isReactions ? nullptr : StoredValues(object, mechanic);

            for (const ScriptProperty& prop : cls->props)
            {
                PropertyValue value = prop.value;

                if (stored)
                {
                    const auto found = stored->find(prop.name);

                    if (found != stored->end() && found->second.index() == prop.value.index())
                    {
                        value = found->second;
                        instance->pushed[prop.name] = found->second;
                    }
                }

                instance->self[prop.name] = ToLua(value);
            }

            instance->self[sol::metatable_key] = cls->meta;

            const std::uint64_t id = object.GetId();

            // Um aviso de contato por objeto, repassado a todas as instancias dele.
            object.SetScriptCollisionCallbacks(
                [this, id](GameObject&, GameObject& other) { OnCollision(id, other, "OnCollisionEnter"); },
                [this, id](GameObject&, GameObject& other) { OnCollision(id, other, "OnCollisionExit"); });

            Instance* raw = instance.get();
            byObject[id].push_back(raw);
            instances.push_back(std::move(instance));
            return raw;
        }

        void OnCollision(std::uint64_t id, GameObject& other, const char* function)
        {
            const auto it = byObject.find(id);

            if (it == byObject.end())
            {
                return;
            }

            const ObjectRef ref = Ref(other);
            const std::vector<Instance*> targets = it->second;   // copia: a lista pode mudar no meio

            for (Instance* instance : targets)
            {
                if (instance->dead || !instance->started) continue;
                CallWith(*instance, function, [&ref](sol::protected_function& f, sol::table& self) { return f(self, ref); });
            }
        }

        // ------------------------------------------------- eventos e acoes

        void StartIfNeeded(Instance& instance)
        {
            if (instance.started || instance.dead) return;
            GameObject* object = Find(instance.id);
            if (!object || !object->IsActiveInHierarchy()) return;
            instance.started = true;
            Call(instance, "Start");
        }

        // Chama a acao (funcao com esse nome) nas instancias do alvo.
        int Deliver(GameObject& target, const std::string& mechanicType, const std::string& action, const sol::object& argument, const sol::object& from)
        {
            const auto it = byObject.find(target.GetId());

            if (it == byObject.end())
            {
                return 0;
            }

            int delivered = 0;
            const std::vector<Instance*> targets = it->second;

            for (Instance* instance : targets)
            {
                if (instance->dead) continue;

                if (instance->mechanic == ReactionsSlot) continue;   // as reacoes nao recebem acoes
                const bool matches = mechanicType.empty() || (mechanicType == "Script" && instance->mechanic == -1) ||
                                     (instance->mechanic >= 0 && instance->mechanicType == mechanicType);

                if (!matches) continue;

                sol::object function = instance->self[action];
                if (function.get_type() != sol::type::function) continue;

                StartIfNeeded(*instance);
                CallWith(*instance, action.c_str(), [&argument, &from](sol::protected_function& f, sol::table& self) { return f(self, argument, from); });
                ++delivered;
            }

            return delivered;
        }

        // Uma mecanica avisou algo: as outras do mesmo objeto ouvem
        // (OnMechanicEvent) e as conexoes chamam as acoes nos alvos.
        void Emit(std::uint64_t id, int mechanic, const std::string& event, const sol::object& argument)
        {
            GameObject* object = Find(id);

            if (!object)
            {
                return;
            }

            if (emitDepth >= 16)
            {
                Report("evento '" + event + "' em '" + object->GetName() + "': conexoes em circulo (parado depois de 16 repasses)");
                return;
            }

            ++emitDepth;
            const Instance* source = mechanic >= 0 ? MechanicOf(id, mechanic) : (mechanic == -1 ? MainOf(id) : nullptr);
            const std::string type = mechanic == TimelineSlot ? std::string("Linha do tempo")
                                   : (source ? (source->mechanic >= 0 ? source->mechanicType : std::string("Script")) : std::string());
            const sol::object self = RefOrNil(object);

            // 1) O proprio objeto ouve.
            if (const auto it = byObject.find(id); it != byObject.end())
            {
                const std::vector<Instance*> listeners = it->second;

                for (Instance* instance : listeners)
                {
                    if (instance == source || instance->dead) continue;
                    StartIfNeeded(*instance);
                    CallWith(*instance, "OnMechanicEvent",
                             [&type, &event, &argument](sol::protected_function& f, sol::table& selfTable) { return f(selfTable, type, event, argument); });
                }
            }

            // 2) Conexoes da mecanica.
            if (mechanic >= 0 && mechanic < static_cast<int>(object->GetMechanics().size()))
            {
                const std::vector<MechanicConnection> connections = object->GetMechanics()[static_cast<size_t>(mechanic)].connections;

                for (const MechanicConnection& connection : connections)
                {
                    if (connection.event != event) continue;

                    GameObject* target = connection.target.empty() ? Find(id) : scene->FindGameObject(connection.target.c_str());

                    if (!target)
                    {
                        if (warnedTargets.insert(connection.target).second)
                        {
                            Report("conexao de '" + std::string(object->GetName()) + "' (" + event + "): objeto '" + connection.target + "' nao existe");
                        }

                        continue;
                    }

                    const sol::object value = connection.argument.empty() ? argument : sol::make_object(lua, connection.argument);
                    Deliver(*target, connection.mechanic, connection.action, value, self);
                }
            }

            // 3) Quem ouve eventos de qualquer objeto (Reacoes "Quando <objeto>: <evento>",
            //    ou um script com OnWorldEvent(fonte, tipo, evento, valor)).
            if (Find(id))
            {
                std::vector<Instance*> listeners;
                for (auto& instance : instances)
                    if (!instance->dead && instance->started && instance->cls && instance->cls->table.valid() &&
                        instance->cls->table["OnWorldEvent"].get_type() == sol::type::function)
                        listeners.push_back(instance.get());

                for (Instance* instance : listeners)
                {
                    if (instance->dead) continue;
                    CallWith(*instance, "OnWorldEvent",
                             [&self, &type, &event, &argument](sol::protected_function& f, sol::table& selfTable)
                             { return f(selfTable, self, type, event, argument); });
                }
            }

            --emitDepth;
        }

        void CreateMissingInstances()
        {
            if (!scene)
            {
                return;
            }

            for (size_t i = 0; i < scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = scene->GetGameObject(i);

                if (!object)
                {
                    continue;
                }

                if (!object->GetScript().empty() && !MainOf(object->GetId()) && !failed.count(object->GetId()))
                {
                    CreateInstance(*object);
                }

                // Uma instancia por mecanica ligada.
                const int mechanicCount = static_cast<int>(object->GetMechanics().size());

                for (int m = 0; m < mechanicCount; ++m)
                {
                    const Mechanic& mechanic = object->GetMechanics()[static_cast<size_t>(m)];

                    if (mechanic.enabled && !mechanic.script.empty() && !MechanicOf(object->GetId(), m) &&
                        !failedMechanics.count({ object->GetId(), m }))
                    {
                        CreateInstance(*object, m);
                    }
                }

                // Reacoes: uma instancia; mudou no Inspetor durante o Play = refaz.
                const std::vector<Reaction>& reactions = object->GetReactions();
                Instance* current = ReactionsOf(object->GetId());
                const std::string key = reactions.empty() ? std::string()
                                                          : "reactions:" + std::to_string(object->GetId()) + ":" + Reactions::Key(reactions);

                if (current && current->mechanicType != key)
                {
                    current->dead = true;
                    current = nullptr;
                }

                if (!key.empty() && !current && !failedReactions.count(key))
                {
                    std::string luaCode, error;

                    if (!Reactions::Compile(reactions, luaCode, error))
                    {
                        failedReactions.insert(key);
                        Report("reações de '" + std::string(object->GetName()) + "': " + error);
                    }
                    else
                    {
                        reactionSources[key] = luaCode;
                        CreateInstance(*object, ReactionsSlot, key);
                    }
                }
            }
        }

        // Mudou no inspetor durante o Play? Passa o valor para o script.
        void SyncProperties(Instance& instance, GameObject& object)
        {
            const std::map<std::string, PropertyValue>* stored = StoredValues(object, instance.mechanic);

            if (!stored)
            {
                return;
            }

            for (const ScriptProperty& prop : instance.cls->props)
            {
                const auto found = stored->find(prop.name);

                if (found == stored->end())
                {
                    continue;
                }

                const PropertyValue& value = found->second;
                const auto pushed = instance.pushed.find(prop.name);

                if (value.index() == prop.value.index() && (pushed == instance.pushed.end() || !SameValue(pushed->second, value)))
                {
                    instance.self[prop.name] = ToLua(value);
                    instance.pushed[prop.name] = value;
                }
            }
        }

        void SweepDead()
        {
            for (auto& instance : instances)
            {
                if (!instance->dead && !Find(instance->id))
                {
                    instance->dead = true;
                }
            }

            instances.erase(std::remove_if(instances.begin(), instances.end(), [this](const std::unique_ptr<Instance>& instance)
            {
                if (instance->dead)
                {
                    auto list = byObject.find(instance->id);

                    if (list != byObject.end())
                    {
                        auto& v = list->second;
                        v.erase(std::remove(v.begin(), v.end(), instance.get()), v.end());
                        if (v.empty()) byObject.erase(list);
                    }

                    return true;
                }

                return false;
            }), instances.end());
        }

        // ------------------------------------------------------------ input

        SDL_Scancode Key(const std::string& name)
        {
            const auto cached = keyCache.find(name);

            if (cached != keyCache.end())
            {
                return cached->second;
            }

            static const std::unordered_map<std::string, SDL_Scancode> aliases = {
                { "space", SDL_SCANCODE_SPACE }, { "espaco", SDL_SCANCODE_SPACE },
                { "shift", SDL_SCANCODE_LSHIFT }, { "ctrl", SDL_SCANCODE_LCTRL }, { "alt", SDL_SCANCODE_LALT },
                { "enter", SDL_SCANCODE_RETURN }, { "return", SDL_SCANCODE_RETURN },
                { "esc", SDL_SCANCODE_ESCAPE }, { "escape", SDL_SCANCODE_ESCAPE },
                { "tab", SDL_SCANCODE_TAB }, { "backspace", SDL_SCANCODE_BACKSPACE },
                { "up", SDL_SCANCODE_UP }, { "down", SDL_SCANCODE_DOWN },
                { "left", SDL_SCANCODE_LEFT }, { "right", SDL_SCANCODE_RIGHT },
                { "cima", SDL_SCANCODE_UP }, { "baixo", SDL_SCANCODE_DOWN },
                { "esquerda", SDL_SCANCODE_LEFT }, { "direita", SDL_SCANCODE_RIGHT },
            };

            const auto alias = aliases.find(Lower(name));
            SDL_Scancode code = alias != aliases.end() ? alias->second : SDL_GetScancodeFromName(name.c_str());

            if (code == SDL_SCANCODE_UNKNOWN)
            {
                Report("tecla desconhecida: \"" + name + "\" (exemplos: \"W\", \"Space\", \"Shift\", \"Left\", \"1\")");
            }

            keyCache[name] = code;
            return code;
        }

        static SDL_GamepadButton Button(const std::string& name)
        {
            static const std::unordered_map<std::string, SDL_GamepadButton> buttons = {
                { "a", SDL_GAMEPAD_BUTTON_SOUTH }, { "south", SDL_GAMEPAD_BUTTON_SOUTH },
                { "b", SDL_GAMEPAD_BUTTON_EAST }, { "east", SDL_GAMEPAD_BUTTON_EAST },
                { "x", SDL_GAMEPAD_BUTTON_WEST }, { "west", SDL_GAMEPAD_BUTTON_WEST },
                { "y", SDL_GAMEPAD_BUTTON_NORTH }, { "north", SDL_GAMEPAD_BUTTON_NORTH },
                { "start", SDL_GAMEPAD_BUTTON_START }, { "back", SDL_GAMEPAD_BUTTON_BACK }, { "select", SDL_GAMEPAD_BUTTON_BACK },
                { "lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER }, { "rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER },
                { "ls", SDL_GAMEPAD_BUTTON_LEFT_STICK }, { "rs", SDL_GAMEPAD_BUTTON_RIGHT_STICK },
                { "up", SDL_GAMEPAD_BUTTON_DPAD_UP }, { "down", SDL_GAMEPAD_BUTTON_DPAD_DOWN },
                { "left", SDL_GAMEPAD_BUTTON_DPAD_LEFT }, { "right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT },
            };

            const auto it = buttons.find(Lower(name));
            return it == buttons.end() ? SDL_GAMEPAD_BUTTON_INVALID : it->second;
        }

        bool KeyDown(const std::string& name) { return services.input && services.input->IsKeyDown(Key(name)); }

        float Axis(const std::string& name)
        {
            const std::string axis = Lower(name);
            Input* input = services.input;

            if (!input)
            {
                return 0.0f;
            }

            if (axis == "horizontal")
            {
                float value = 0.0f;
                if (input->IsKeyDown(SDL_SCANCODE_D) || input->IsKeyDown(SDL_SCANCODE_RIGHT)) value += 1.0f;
                if (input->IsKeyDown(SDL_SCANCODE_A) || input->IsKeyDown(SDL_SCANCODE_LEFT)) value -= 1.0f;
                return std::clamp(value + input->GetGamepadLeftX(), -1.0f, 1.0f);
            }

            if (axis == "vertical")
            {
                float value = 0.0f;
                if (input->IsKeyDown(SDL_SCANCODE_W) || input->IsKeyDown(SDL_SCANCODE_UP)) value += 1.0f;
                if (input->IsKeyDown(SDL_SCANCODE_S) || input->IsKeyDown(SDL_SCANCODE_DOWN)) value -= 1.0f;
                return std::clamp(value + input->GetGamepadLeftY(), -1.0f, 1.0f);
            }

            if (axis == "mousex") return input->GetMouseDeltaX();
            if (axis == "mousey") return -input->GetMouseDeltaY();
            if (axis == "lookx") return input->GetGamepadRightX();
            if (axis == "looky") return input->GetGamepadRightY();

            Report("eixo desconhecido: \"" + name + "\" (use Horizontal, Vertical, MouseX, MouseY, LookX, LookY)");
            return 0.0f;
        }

        void MousePosition(float& x, float& y) const
        {
            x = y = 0.0f;

            if (services.mousePosition)
            {
                services.mousePosition(x, y);
            }
            else if (services.input)
            {
                x = services.input->GetMouseX();
                y = services.input->GetMouseY();
            }
        }

        void ViewSize(float& width, float& height) const
        {
            width = 1280.0f;
            height = 720.0f;

            if (services.viewSize)
            {
                services.viewSize(width, height);
            }
        }

        // ------------------------------------------------- telas de UI (.vui)

        const UILayout* ScreenLayout(const std::string& path)
        {
            auto it = screens.find(path);

            if (it == screens.end())
            {
                LoadedScreen loaded;
                std::string text, error;

                if (!FileSystem::ReadTextFile(FileSystem::ResolvePath(path), text))
                {
                    Report("tela de UI não encontrada: " + path);
                }
                else if (!loaded.layout.LoadFromString(text, error))
                {
                    Report("tela de UI " + path + ": " + error);
                }
                else
                {
                    loaded.ok = true;
                }

                it = screens.emplace(path, std::move(loaded)).first;
            }

            return it->second.ok ? &it->second.layout : nullptr;
        }

        // "{pontos}" -> Game.data.pontos; "{Jogador.vida}" -> vida do objeto; "{Jogador.x}" -> propriedade.
        bool UIText(const std::string& key, std::string& out)
        {
            const size_t dot = key.find('.');

            if (dot != std::string::npos)
            {
                const GameObject* object = scene ? scene->FindGameObject(key.substr(0, dot).c_str()) : nullptr;
                if (!object) return false;
                const auto found = object->GetProperties().find(key.substr(dot + 1));
                if (found == object->GetProperties().end()) return false;
                if (const std::string* s = std::get_if<std::string>(&found->second)) { out = *s; return true; }
                if (const bool* b = std::get_if<bool>(&found->second)) { out = *b ? "sim" : "não"; return true; }
                return false;   // numeros: UINumber formata
            }

            sol::object value = lua["Game"]["data"][key];
            if (value.is<std::string>()) { out = value.as<std::string>(); return true; }
            if (value.is<bool>()) { out = value.as<bool>() ? "sim" : "não"; return true; }
            return false;
        }

        bool UINumber(const std::string& key, float& value, float& maximum)
        {
            const size_t dot = key.find('.');

            if (dot != std::string::npos)
            {
                const GameObject* object = scene ? scene->FindGameObject(key.substr(0, dot).c_str()) : nullptr;
                if (!object) return false;
                const std::string field = key.substr(dot + 1);

                if ((field == "vida" || field == "health") && object->HasHealth())
                {
                    value = object->GetHealthState().current;
                    maximum = object->GetHealth().maxHealth;
                    return true;
                }

                if ((field == "vidaMax" || field == "maxHealth") && object->HasHealth())
                {
                    value = maximum = object->GetHealth().maxHealth;
                    return true;
                }

                const auto found = object->GetProperties().find(field);
                if (found == object->GetProperties().end()) return false;
                if (const float* f = std::get_if<float>(&found->second)) { value = *f; return true; }
                return false;
            }

            sol::object data = lua["Game"]["data"][key];
            if (data.is<double>()) { value = static_cast<float>(data.as<double>()); return true; }
            return false;
        }

        // Aviso de Game.Message: painel escuro embaixo do meio da tela, some no fim.
        void DrawMessage(float dt)
        {
            if (messageTime <= 0.0f || messageText.empty()) return;
            messageTime -= dt;
            if (!services.ui || !services.font || !services.font->IsValid()) return;
            float width = 0.0f, height = 0.0f;
            ViewSize(width, height);
            const float scale = std::max(height / 1080.0f, 0.5f);
            const float size = std::max(34.0f * scale, 22.0f);
            const float textScale = size / services.font->GetSize();
            const float textWidth = services.font->MeasureWidth(messageText, textScale);
            const float fade = std::clamp(std::min(messageTime, messageDuration - messageTime) / 0.25f, 0.0f, 1.0f);
            const float boxW = textWidth + 48.0f * scale;
            const float boxH = size + 28.0f * scale;
            const float y = height * 0.72f;
            services.ui->Rect(width * 0.5f - boxW * 0.5f, y - boxH * 0.5f, boxW, boxH, Color(0.03f, 0.04f, 0.07f, 0.72f * fade));
            services.ui->TextCentered(*services.font, messageText, width * 0.5f, y - size * 0.55f, Color(1.0f, 1.0f, 1.0f, fade), textScale);
        }

        void DrawScreens()
        {
            if (!services.ui || !scene)
            {
                return;
            }

            float width = 0.0f, height = 0.0f;
            ViewSize(width, height);

            UIDrawContext context;
            context.renderer = services.ui;
            context.widgets = &widgets;
            context.font = services.font && services.font->IsValid() ? services.font : nullptr;
            context.textOverrides = &uiTexts;
            context.motion = &uiMotion;
            if (services.assets) context.loadTexture = [this](const std::string& path) { return services.assets->LoadTexture(path, true); };
            context.bindings.text = [this](const std::string& key, std::string& out) { return UIText(key, out); };
            context.bindings.number = [this](const std::string& key, float& value, float& maximum) { return UINumber(key, value, maximum); };

            // Junta antes: um botao pode ligar/desligar telas ou criar objetos.
            std::vector<std::uint64_t> owners;
            for (size_t i = 0; i < scene->GetGameObjectCount(); ++i)
            {
                const GameObject* object = scene->GetGameObject(i);
                if (object && object->HasUIScreen() && object->IsActiveInHierarchy()) owners.push_back(object->GetId());
            }

            for (const std::uint64_t id : owners)
            {
                GameObject* owner = Find(id);
                if (!owner) continue;
                const std::string path = owner->GetUIScreen();
                const UILayout* layout = ScreenLayout(path);
                if (!layout) continue;

                const int clicked = DrawUILayout(*layout, width, height, context);
                if (clicked < 0) continue;

                const UIElement& element = layout->elements[static_cast<size_t>(clicked)];
                uiClickedNow.insert(element.name);

                switch (element.action)
                {
                case UIAction::LoadScene:
                    if (services.loadScene && !element.target.empty()) services.loadScene(element.target);
                    break;

                case UIAction::OpenScreen:
                {
                    GameObject* other = nullptr;
                    for (size_t i = 0; i < scene->GetGameObjectCount() && !other; ++i)
                    {
                        GameObject* candidate = scene->GetGameObject(i);
                        if (candidate && candidate->GetUIScreen() == element.target) other = candidate;
                    }
                    if (!other && !element.target.empty())
                    {
                        other = &scene->CreateGameObject(("Tela: " + fs::path(element.target).stem().string()).c_str());
                        other->SetUIScreen(element.target);
                    }
                    if (other) other->SetActive(true);
                    widgets.FocusFirst();
                    break;
                }

                case UIAction::CloseScreen:
                    owner->SetActive(false);
                    widgets.FocusFirst();
                    break;

                case UIAction::Quit:
                    if (services.quit) services.quit();
                    break;

                case UIAction::Event:
                case UIAction::None:
                    break;
                }
            }
        }

        // -------------------------------------------------------- bindings

        void Bind();
        void BindGameplay();
        void BindVector();
        void BindObject();
        void BindCamera();
        void BindScene();
        void BindInput();
        void BindAudio();
        void BindUI();
        void BindTween();
    };

    // =====================================================================
    // API do Lua
    // =====================================================================

    void ScriptSystem::Impl::BindVector()
    {
        using V = Vector3;

        lua.new_usertype<V>("Vec3",
            sol::call_constructor, sol::factories(
                []() { return V(0.0f, 0.0f, 0.0f); },
                [](float x, float y, float z) { return V(x, y, z); }),
            // Propriedades com funcoes (e nao &V::x): o sol2 3.3.0 nao
            // compila ponteiro para membro no Clang (macOS).
            "x", sol::property([](const V& v) { return v.x; }, [](V& v, float value) { v.x = value; }),
            "y", sol::property([](const V& v) { return v.y; }, [](V& v, float value) { v.y = value; }),
            "z", sol::property([](const V& v) { return v.z; }, [](V& v, float value) { v.z = value; }),
            sol::meta_function::addition, [](const V& a, const V& b) { return a + b; },
            sol::meta_function::subtraction, [](const V& a, const V& b) { return a - b; },
            sol::meta_function::multiplication, sol::overload(
                [](const V& a, float s) { return a * s; },
                [](float s, const V& a) { return a * s; },
                [](const V& a, const V& b) { return a * b; }),
            sol::meta_function::division, [](const V& a, float s) { return a / s; },
            sol::meta_function::unary_minus, [](const V& a) { return -a; },
            sol::meta_function::equal_to, [](const V& a, const V& b) { return a == b; },
            sol::meta_function::to_string, [](const V& a)
            {
                char text[96];
                std::snprintf(text, sizeof(text), "Vec3(%.3g, %.3g, %.3g)", a.x, a.y, a.z);
                return std::string(text);
            },
            "Length", &V::Length,
            "LengthSquared", &V::LengthSquared,
            "Normalized", &V::Normalized,
            "Dot", &V::Dot,
            "Cross", &V::Cross,
            "Lerp", [](const V& a, const V& b, float t) { return V::Lerp(a, b, t); },
            "Distance", [](const V& a, const V& b) { return (a - b).Length(); },
            "Flat", [](const V& a) { return V(a.x, 0.0f, a.z); });

        sol::table vec3 = lua["Vec3"];
        vec3["zero"] = V(0.0f, 0.0f, 0.0f);
        vec3["one"] = V(1.0f, 1.0f, 1.0f);
        vec3["up"] = V(0.0f, 1.0f, 0.0f);
        vec3["right"] = V(1.0f, 0.0f, 0.0f);
        vec3["forward"] = V(0.0f, 0.0f, 1.0f);
    }

    void ScriptSystem::Impl::BindObject()
    {
        Impl* self = this;

        auto axis = [self](const ObjectRef& ref, float x, float y, float z)
        {
            const Matrix4 world = self->Resolve(ref).GetWorldMatrix();
            return Vector3(world.m[0] * x + world.m[4] * y + world.m[8] * z,
                           world.m[1] * x + world.m[5] * y + world.m[9] * z,
                           world.m[2] * x + world.m[6] * y + world.m[10] * z).Normalized();
        };

        sol::usertype<ObjectRef> objectType = lua.new_usertype<ObjectRef>("GameObject",
            sol::no_constructor,

            "name", sol::property(
                [self](const ObjectRef& r) { return std::string(self->Resolve(r).GetName()); },
                [self](const ObjectRef& r, const std::string& v) { self->Resolve(r).SetName(v.c_str()); }),
            "id", sol::readonly_property([](const ObjectRef& r) { return static_cast<double>(r.id); }),
            "active", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).IsActive(); },
                [self](const ObjectRef& r, bool v) { self->Resolve(r).SetActive(v); }),

            // Transform (local; rotacao em graus).
            "position", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetTransform().position; },
                [self](const ObjectRef& r, const Vector3& v) { self->Resolve(r).GetTransform().position = v; }),
            "rotation", sol::property(
                [self](const ObjectRef& r)
                {
                    const Vector3 rad = self->Resolve(r).GetTransform().rotation;
                    return Vector3(ToDegrees(rad.x), ToDegrees(rad.y), ToDegrees(rad.z));
                },
                [self](const ObjectRef& r, const Vector3& v)
                {
                    self->Resolve(r).GetTransform().rotation = Vector3(ToRadians(v.x), ToRadians(v.y), ToRadians(v.z));
                }),
            "scale", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetTransform().scale; },
                [self](const ObjectRef& r, const Vector3& v) { self->Resolve(r).GetTransform().scale = v; }),
            "worldPosition", sol::readonly_property([self](const ObjectRef& r) { return self->Resolve(r).GetWorldPosition(); }),
            "forward", sol::readonly_property([axis](const ObjectRef& r) { return axis(r, 0.0f, 0.0f, 1.0f); }),
            "right", sol::readonly_property([axis](const ObjectRef& r) { return axis(r, 1.0f, 0.0f, 0.0f); }),
            "up", sol::readonly_property([axis](const ObjectRef& r) { return axis(r, 0.0f, 1.0f, 0.0f); }),

            "Translate", [self](const ObjectRef& r, const Vector3& delta) { self->Resolve(r).GetTransform().position += delta; },
            "Rotate", [self](const ObjectRef& r, const Vector3& degrees)
            {
                self->Resolve(r).GetTransform().rotation += Vector3(ToRadians(degrees.x), ToRadians(degrees.y), ToRadians(degrees.z));
            },
            "LookAt", [self](const ObjectRef& r, const Vector3& target)
            {
                GameObject& object = self->Resolve(r);
                const Vector3 direction = (target - object.GetWorldPosition()).Normalized();

                if (direction.LengthSquared() > 0.0f)
                {
                    // Frente = +Z (eixo azul do gizmo).
                    const float yaw = std::atan2(direction.x, direction.z);
                    const float pitch = -std::asin(std::clamp(direction.y, -1.0f, 1.0f));
                    object.GetTransform().rotation = Vector3(pitch, yaw, 0.0f);
                }
            },

            // Fisica.
            "velocity", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetBody().velocity; },
                [self](const ObjectRef& r, const Vector3& v) { self->Resolve(r).GetBody().velocity = v; }),
            "angularVelocity", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetBody().angularVelocity; },
                [self](const ObjectRef& r, const Vector3& v) { self->Resolve(r).GetBody().angularVelocity = v; }),
            "grounded", sol::readonly_property([self](const ObjectRef& r) { return self->Resolve(r).GetBody().grounded; }),
            "mass", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetBody().mass; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetBody().mass = std::max(v, 0.001f); }),
            "bodyType", sol::property(
                [self](const ObjectRef& r)
                {
                    switch (self->Resolve(r).GetBody().type)
                    {
                    case BodyType::Dynamic: return std::string("dynamic");
                    case BodyType::Kinematic: return std::string("kinematic");
                    case BodyType::Character: return std::string("character");
                    default: return std::string("static");
                    }
                },
                [self](const ObjectRef& r, const std::string& v)
                {
                    const std::string type = Lower(v);
                    BodyType body = BodyType::Static;
                    if (type == "dynamic") body = BodyType::Dynamic;
                    else if (type == "kinematic") body = BodyType::Kinematic;
                    else if (type == "character") body = BodyType::Character;
                    else if (type != "static") throw std::runtime_error("bodyType deve ser \"static\", \"dynamic\", \"kinematic\" ou \"character\"");
                    self->Resolve(r).SetBodyType(body);
                }),
            "stepHeight", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetBody().stepHeight; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetBody().stepHeight = std::max(v, 0.0f); }),
            "maxSlope", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetBody().maxSlope; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetBody().maxSlope = std::clamp(v, 0.0f, 89.0f); }),
            "AddImpulse", [self](const ObjectRef& r, const Vector3& impulse) { self->Resolve(r).AddImpulse(impulse); },

            // Aparencia.
            "color", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetMaterial().GetBaseColor(); },
                [self](const ObjectRef& r, const Vector3& v) { self->Resolve(r).GetMaterial().SetBaseColor(v); }),

            // Luz (objetos com Luz no inspetor).
            "HasLight", [self](const ObjectRef& r) { return self->Resolve(r).HasLight(); },
            "lightEnabled", sol::property(
                [self](const ObjectRef& r) { const GameObject& o = self->Resolve(r); return o.HasLight() && o.GetLight().enabled; },
                [self](const ObjectRef& r, bool v) { GameObject& o = self->Resolve(r); Light l = o.GetLight(); l.enabled = v; o.SetLight(l); }),
            "lightColor", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetLight().color; },
                [self](const ObjectRef& r, const Vector3& v) { GameObject& o = self->Resolve(r); Light l = o.GetLight(); l.color = v; o.SetLight(l); }),
            "lightIntensity", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetLight().intensity; },
                [self](const ObjectRef& r, float v) { GameObject& o = self->Resolve(r); Light l = o.GetLight(); l.intensity = std::max(v, 0.0f); o.SetLight(l); }),
            "lightRange", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetLight().range; },
                [self](const ObjectRef& r, float v) { GameObject& o = self->Resolve(r); Light l = o.GetLight(); l.range = v; o.SetLight(l); }),

            "lightShadows", sol::property(
                [self](const ObjectRef& r) { const GameObject& o = self->Resolve(r); return o.HasLight() && o.GetLight().castShadows; },
                [self](const ObjectRef& r, bool v) { GameObject& o = self->Resolve(r); Light l = o.GetLight(); l.castShadows = v; o.SetLight(l); }),

            // Material: brilho proprio e transparencia.
            "emission", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetMaterial().GetSurface().emissionColor; },
                [self](const ObjectRef& r, const Vector3& v) { self->Resolve(r).GetMaterial().GetSurface().emissionColor = v; }),
            "emissionStrength", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetMaterial().GetSurface().emissionStrength; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetMaterial().GetSurface().emissionStrength = std::max(v, 0.0f); }),
            "opacity", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetMaterial().GetSurface().opacity; },
                [self](const ObjectRef& r, float v)
                {
                    MaterialSurface& surface = self->Resolve(r).GetMaterial().GetSurface();
                    surface.opacity = std::clamp(v, 0.0f, 1.0f);

                    // Ficar translucido pelo script ja liga a transparencia.
                    if (surface.opacity < 1.0f && surface.alphaMode == AlphaMode::Opaque)
                    {
                        surface.alphaMode = AlphaMode::Blend;
                    }
                }),

            // Particulas.
            // Juntas.
            "HasJoint", [self](const ObjectRef& r) { return self->Resolve(r).HasJoint(); },
            "BreakJoint", [self](const ObjectRef& r) { self->Resolve(r).RemoveJoint(); },
            "jointMotorSpeed", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetJoint().motorSpeed; },
                [self](const ObjectRef& r, float v) { JointSettings& j = self->Resolve(r).GetJoint(); j.motorSpeed = v; }),
            "jointMotor", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetJoint().motor; },
                [self](const ObjectRef& r, bool v) { self->Resolve(r).GetJoint().motor = v; }),

            // Veiculo (carro): comandos de -1 a 1 e leitura de velocidade.
            "HasVehicle", [self](const ObjectRef& r) { return self->Resolve(r).HasVehicle(); },
            "vehicleThrottle", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().throttle; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetVehicle().throttle = std::clamp(v, -1.0f, 1.0f); }),
            "vehicleSteering", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().steering; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetVehicle().steering = std::clamp(v, -1.0f, 1.0f); }),
            "vehicleBrake", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().brake; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetVehicle().brake = std::clamp(v, 0.0f, 1.0f); }),
            "vehicleHandbrake", sol::property(
                [self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().handBrake; },
                [self](const ObjectRef& r, float v) { self->Resolve(r).GetVehicle().handBrake = std::clamp(v, 0.0f, 1.0f); }),
            "vehicleSpeed", sol::property([self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().speed; }),
            "vehicleRpm", sol::property([self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().rpm; }),
            "vehicleGear", sol::property([self](const ObjectRef& r) { return self->Resolve(r).GetVehicle().gear; }),

            "HasTerrain", [self](const ObjectRef& r) { return self->Resolve(r).HasTerrain(); },
            "TerrainHeight", [self](const ObjectRef& r, float x, float z, sol::this_state state) -> sol::object
            {
                float y = 0.0f;
                if (self->Resolve(r).GetTerrainHeight(x, z, y)) return sol::make_object(state, y);
                return sol::lua_nil;
            },
            // Camada pintada em (x, z): 1 a 8 (nil fora, num buraco ou sem camadas).
            "TerrainLayerAt", [self](const ObjectRef& r, float x, float z, sol::this_state state) -> sol::object
            {
                const int layer = self->Resolve(r).GetTerrainLayerAt(x, z);
                if (layer >= 0) return sol::make_object(state, layer + 1);
                return sol::lua_nil;
            },

            "HasParticles", [self](const ObjectRef& r) { return self->Resolve(r).HasParticles(); },
            "PlayParticles", [self](const ObjectRef& r)
            {
                GameObject& o = self->Resolve(r);
                if (!o.HasParticles()) throw std::runtime_error("'" + std::string(o.GetName()) + "' nao tem particulas");
                o.GetParticles().Play();
            },
            "StopParticles", [self](const ObjectRef& r, sol::optional<bool> clear)
            {
                GameObject& o = self->Resolve(r);
                if (!o.HasParticles()) return;
                o.GetParticles().Stop();
                if (clear.value_or(false)) o.GetParticles().Clear();
            },
            "EmitParticles", [self](const ObjectRef& r, int count)
            {
                GameObject& o = self->Resolve(r);
                if (!o.HasParticles()) throw std::runtime_error("'" + std::string(o.GetName()) + "' nao tem particulas");
                o.GetParticles().Update(0.0f, o.GetWorldMatrix()); // posicao atual do objeto
                o.GetParticles().Emit(std::clamp(count, 0, 5000));
            },
            "SetParticles", [self](const ObjectRef& r, const std::string& preset)
            {
                const auto& names = ParticleEmitter::PresetNames();
                if (std::find(names.begin(), names.end(), preset) == names.end())
                    throw std::runtime_error("particulas '" + preset + "' nao existem (use fogo, fumaca, faiscas, chuva, explosao ou magia)");
                self->Resolve(r).AddParticles(ParticleEmitter::Preset(preset));
            },
            "particleRate", sol::property(
                [self](const ObjectRef& r) { const GameObject& o = self->Resolve(r); return o.HasParticles() ? o.GetParticles().settings.rate : 0.0f; },
                [self](const ObjectRef& r, float v) { GameObject& o = self->Resolve(r); if (o.HasParticles()) o.GetParticles().settings.rate = std::max(v, 0.0f); }),
            "particleCount", sol::property(
                [self](const ObjectRef& r) { const GameObject& o = self->Resolve(r); return o.HasParticles() ? static_cast<int>(o.GetParticles().GetCount()) : 0; }),

            // Animacao (modelos com esqueleto; vale tambem para o modelo filho).
            "HasAnimator", [self](const ObjectRef& r) { return self->AnimatorOf(r) != nullptr; },
            // Linha do tempo: o:PlayTimeline("Abrir cofre") (sem nome = a primeira)
            "PlayTimeline", [self](const ObjectRef& r, sol::optional<std::string> name)
            {
                GameObject& o = self->Resolve(r);
                const int index = self->TimelineIndex(o, name);
                if (index < 0) throw std::runtime_error("'" + std::string(o.GetName()) + "' nao tem a linha do tempo '" + name.value_or("") + "'");
                self->timelineStates[{ o.GetId(), index }] = { 0.0f, true, true };
            },
            "PauseTimeline", [self](const ObjectRef& r, sol::optional<std::string> name)
            {
                GameObject& o = self->Resolve(r);
                const auto it = self->timelineStates.find({ o.GetId(), self->TimelineIndex(o, name) });
                if (it != self->timelineStates.end()) it->second.playing = false;
            },
            "ResumeTimeline", [self](const ObjectRef& r, sol::optional<std::string> name)
            {
                GameObject& o = self->Resolve(r);
                const int index = self->TimelineIndex(o, name);
                if (index < 0) return;
                auto& state = self->timelineStates[{ o.GetId(), index }];
                state.playing = true;
            },
            "StopTimeline", [self](const ObjectRef& r, sol::optional<std::string> name)
            {
                GameObject& o = self->Resolve(r);
                self->timelineStates.erase({ o.GetId(), self->TimelineIndex(o, name) });
            },
            "IsTimelinePlaying", [self](const ObjectRef& r, sol::optional<std::string> name)
            {
                GameObject& o = self->Resolve(r);
                const auto it = self->timelineStates.find({ o.GetId(), self->TimelineIndex(o, name) });
                return it != self->timelineStates.end() && it->second.playing;
            },
            "GetTimelineTime", [self](const ObjectRef& r, sol::optional<std::string> name)
            {
                GameObject& o = self->Resolve(r);
                const auto it = self->timelineStates.find({ o.GetId(), self->TimelineIndex(o, name) });
                return it != self->timelineStates.end() ? it->second.time : 0.0f;
            },
            "SetTimelineTime", [self](const ObjectRef& r, sol::optional<std::string> name, float time)
            {
                GameObject& o = self->Resolve(r);
                const int index = self->TimelineIndex(o, name);
                if (index < 0) return;
                const Timeline& timeline = o.GetTimelines()[static_cast<size_t>(index)];
                auto& state = self->timelineStates[{ o.GetId(), index }];
                state.time = std::clamp(time, 0.0f, timeline.length);
                state.fresh = false;
                TimelineEval::Apply(*self->scene, o, timeline, state.time);
            },
            "PlayAnimation", [self](const ObjectRef& r, const std::string& name, sol::optional<float> fade)
            {
                Animator* animator = self->AnimatorOf(r);

                if (!animator)
                {
                    throw std::runtime_error("'" + std::string(self->Resolve(r).GetName()) + "' nao tem animador");
                }

                if (!animator->Play(name, fade.value_or(0.25f)))
                {
                    throw std::runtime_error("animacao '" + name + "' nao existe");
                }

                // Com o Movimento ligado, a animacao do script fica por cima ate StopAnimation.
                GameObject* animated = self->AnimatedOf(r);
                if (animated && animated->GetLocomotion().enabled)
                {
                    animated->GetMovement().suspended = true;
                    animated->GetMovement().resumeWhenFinished = false;
                }
            },
            "StopAnimation", [self](const ObjectRef& r, sol::optional<float> fade)
            {
                GameObject* animated = self->AnimatedOf(r);
                if (!animated) return;

                if (animated->GetLocomotion().enabled)
                {
                    // Volta para o Movimento (a animacao do estado entra com mistura).
                    animated->GetMovement().suspended = false;
                    animated->GetMovement().started = false;
                    return;
                }

                animated->GetAnimator().Stop(fade.value_or(0.25f));
            },
            "GetAnimations", [self](const ObjectRef& r, sol::this_state state)
            {
                sol::state_view lua(state);
                sol::table names = lua.create_table();
                const Animator* animator = self->AnimatorOf(r);

                if (animator && animator->GetData())
                {
                    int index = 1;

                    for (const AnimationClip& clip : animator->GetData()->clips)
                    {
                        names[index++] = clip.name;
                    }
                }

                return names;
            },
            "animation", sol::property(
                [self](const ObjectRef& r) { const Animator* a = self->AnimatorOf(r); return a ? a->GetCurrentName() : std::string(); }),
            "animationSpeed", sol::property(
                [self](const ObjectRef& r) { const Animator* a = self->AnimatorOf(r); return a ? a->speed : 0.0f; },
                [self](const ObjectRef& r, float v) { if (Animator* a = self->AnimatorOf(r)) a->speed = v; }),
            "animationLoop", sol::property(
                [self](const ObjectRef& r) { const Animator* a = self->AnimatorOf(r); return a && a->loop; },
                [self](const ObjectRef& r, bool v) { if (Animator* a = self->AnimatorOf(r)) a->loop = v; }),

            // Hierarquia.
            "parent", sol::property(
                [self](const ObjectRef& r) { return self->RefOrNil(self->Resolve(r).GetParent()); },
                [self](const ObjectRef& r, sol::object parent)
                {
                    GameObject& object = self->Resolve(r);

                    if (parent.is<ObjectRef>())
                    {
                        object.SetParent(&self->Resolve(parent.as<ObjectRef>()));
                    }
                    else
                    {
                        object.SetParent(nullptr);
                    }
                }),

            // Propriedades do objeto (as mesmas do inspetor).
            "Get", [self](const ObjectRef& r, const std::string& name, sol::object fallback) -> sol::object
            {
                GameObject& object = self->Resolve(r);

                if (!object.HasProperty(name))
                {
                    return fallback;
                }

                return self->ToLua(object.GetProperties().at(name));
            },
            "Set", [self](const ObjectRef& r, const std::string& name, sol::object value)
            {
                bool ok = false;
                const PropertyValue converted = self->FromLua(value, ok);

                if (!ok)
                {
                    throw std::runtime_error("Set: so aceita numero, true/false, texto ou Vec3");
                }

                self->Resolve(r).SetProperty(name, converted);
            },
            "Has", [self](const ObjectRef& r, const std::string& name) { return self->Resolve(r).HasProperty(name); },

            // O script de outro objeto (para chamar funcoes dele).
            "script", sol::readonly_property([self](const ObjectRef& r) -> sol::object
            {
                Instance* main = self->MainOf(r.id);

                if (!main)
                {
                    return sol::make_object(self->lua, sol::lua_nil);
                }

                return main->self;
            }),

            "IsValid", [self](const ObjectRef& r) { return self->Find(r.id) != nullptr; },
            "Destroy", [self](const ObjectRef& r)
            {
                if (GameObject* object = self->Find(r.id))
                {
                    self->scene->DestroyGameObject(object);
                    self->RebuildLive();
                }
            },

            sol::meta_function::equal_to, [](const ObjectRef& a, const ObjectRef& b) { return a.id == b.id; },
            sol::meta_function::to_string, [self](const ObjectRef& r)
            {
                GameObject* object = self->Find(r.id);
                return object ? std::string("GameObject(\"") + object->GetName() + "\")" : std::string("GameObject(destruido)");
            });

        // ---- Mecanicas (Gameplay Composer) ----
        // obj:Send("Abrir", arg): chama a acao em todas as mecanicas (e no script) do objeto.
        objectType["Send"] = [self](const ObjectRef& r, const std::string& action, sol::optional<sol::object> argument)
        {
            GameObject& target = self->Resolve(r);
            return self->Deliver(target, std::string(), action, argument ? *argument : sol::make_object(self->lua, sol::lua_nil),
                                 sol::make_object(self->lua, sol::lua_nil));
        };
        // obj:GetMechanic("Inventário") -> a tabela da mecanica (para ler o estado e chamar funcoes) ou nil.
        objectType["GetMechanic"] = [self](const ObjectRef& r, const std::string& type) -> sol::object
        {
            self->Resolve(r);
            Instance* instance = self->MechanicOfType(r.id, type);

            if (!instance)
            {
                return sol::make_object(self->lua, sol::lua_nil);
            }

            self->StartIfNeeded(*instance);
            return instance->self;
        };
        objectType["HasMechanic"] = [self](const ObjectRef& r, const std::string& type)
        {
            return self->Resolve(r).FindMechanic(type) != nullptr;
        };

        // ---- Hierarquia ----
        // obj:GetChildren() -> filhos diretos (lista).
        objectType["GetChildren"] = [self](const ObjectRef& r)
        {
            GameObject& parent = self->Resolve(r);
            sol::table list = self->lua.create_table();
            int index = 1;

            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = self->scene->GetGameObject(i);
                if (object && object->GetParent() == &parent) list[index++] = self->Ref(*object);
            }

            return list;
        };
        // obj:FindAnimated() -> o proprio objeto ou o primeiro descendente com animador (ou nil).
        objectType["FindAnimated"] = [self](const ObjectRef& r) -> sol::object
        {
            GameObject& root = self->Resolve(r);
            if (root.HasAnimator()) return sol::make_object(self->lua, self->Ref(root));

            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = self->scene->GetGameObject(i);
                if (!object || !object->HasAnimator()) continue;

                for (const GameObject* p = object->GetParent(); p; p = p->GetParent())
                {
                    if (p == &root) return sol::make_object(self->lua, self->Ref(*object));
                }
            }

            return sol::make_object(self->lua, sol::lua_nil);
        };
        // obj:HasAnimation("Walk") -> o modelo tem essa animacao?
        objectType["HasAnimation"] = [self](const ObjectRef& r, const std::string& name)
        {
            const GameObject& object = self->Resolve(r);
            return object.HasAnimator() && object.GetAnimator().GetData() && object.GetAnimator().GetData()->FindClip(name) >= 0;
        };

        // ---- Movimento (estados automaticos e IK) ----
        // obj:PlayAnimationOnce("Attack", 0.1, segurar) toca uma vez por cima do Movimento.
        objectType["PlayAnimationOnce"] = [self](const ObjectRef& r, const std::string& name, sol::optional<float> fade, sol::optional<bool> hold)
        {
            GameObject* animated = self->AnimatedOf(r);
            if (!animated) throw std::runtime_error("'" + std::string(self->Resolve(r).GetName()) + "' nao tem animador");
            if (!animated->GetAnimator().Play(name, fade.value_or(0.15f), PlayMode::Once))
                throw std::runtime_error("animacao '" + name + "' nao existe");

            LocomotionRuntime& movement = animated->GetMovement();
            movement.suspended = true;
            movement.resumeWhenFinished = !hold.value_or(false);
        };
        objectType["IsAnimationFinished"] = [self](const ObjectRef& r)
        {
            const Animator* a = self->AnimatorOf(r);
            return a && a->IsFinished();
        };
        objectType["autoAnimate"] = sol::property(
            [self](const ObjectRef& r) { GameObject* a = self->AnimatedOf(r); return a && a->GetLocomotion().enabled; },
            [self](const ObjectRef& r, bool on)
            {
                GameObject* a = self->AnimatedOf(r);
                if (!a) throw std::runtime_error("'" + std::string(self->Resolve(r).GetName()) + "' nao tem animador");
                a->GetLocomotion().enabled = on;
                a->GetMovement().suspended = false;
                a->GetMovement().started = false;
            });
        objectType["movementState"] = sol::readonly_property([self](const ObjectRef& r)
        {
            GameObject* a = self->AnimatedOf(r);
            return std::string(a && a->GetLocomotion().enabled ? MoveStateId(a->GetMovement().state) : "");
        });
        objectType["movementSpeed"] = sol::readonly_property([self](const ObjectRef& r)
        {
            GameObject* a = self->AnimatedOf(r);
            return a ? a->GetMovement().speed : 0.0f;
        });
        objectType["feetIK"] = sol::property(
            [self](const ObjectRef& r) { GameObject* a = self->AnimatedOf(r); return a && a->GetLocomotion().feetIK; },
            [self](const ObjectRef& r, bool on) { if (GameObject* a = self->AnimatedOf(r)) a->GetLocomotion().feetIK = on; });

        // Alvo: objeto, nome de objeto ou Vec3 (no mundo).
        auto goalFrom = [self](sol::object target, LocomotionRuntime::Goal& goal)
        {
            if (target.is<ObjectRef>())
            {
                goal.useObject = true;
                goal.object = self->Resolve(target.as<ObjectRef>()).GetId();
            }
            else if (target.is<std::string>())
            {
                GameObject* found = self->scene ? self->scene->FindGameObject(target.as<std::string>().c_str()) : nullptr;
                if (!found) throw std::runtime_error("objeto '" + target.as<std::string>() + "' nao existe");
                goal.useObject = true;
                goal.object = found->GetId();
            }
            else if (target.is<Vector3>())
            {
                goal.useObject = false;
                goal.point = target.as<Vector3>();
            }
            else
            {
                throw std::runtime_error("alvo precisa ser um objeto, um nome ou um Vec3");
            }
            goal.active = true;
        };

        // obj:HeadLookAt(alvo, peso) / obj:StopHeadLook()  -- a cabeca olha (alvo = objeto, nome ou Vec3)
        objectType["HeadLookAt"] = [self, goalFrom](const ObjectRef& r, sol::object target, sol::optional<float> weight)
        {
            GameObject* a = self->AnimatedOf(r);
            if (!a) throw std::runtime_error("'" + std::string(self->Resolve(r).GetName()) + "' nao tem animador");
            LocomotionRuntime::Goal& look = a->GetMovement().look;
            goalFrom(target, look);
            look.weight = std::clamp(weight.value_or(1.0f), 0.0f, 1.0f);
        };
        objectType["StopHeadLook"] = [self](const ObjectRef& r)
        {
            if (GameObject* a = self->AnimatedOf(r)) a->GetMovement().look.active = false;
        };

        // obj:SetIKTarget("maoDireita", alavanca, 1) / obj:ClearIKTarget("maoDireita")
        objectType["SetIKTarget"] = [self, goalFrom](const ObjectRef& r, const std::string& chainName, sol::object target, sol::optional<float> weight)
        {
            GameObject* a = self->AnimatedOf(r);
            if (!a) throw std::runtime_error("'" + std::string(self->Resolve(r).GetName()) + "' nao tem animador");
            IKChain chain;
            if (!IKChainFromName(chainName, chain))
                throw std::runtime_error("parte '" + chainName + "' nao existe (use maoEsquerda, maoDireita, peEsquerdo ou peDireito)");
            LocomotionRuntime::Goal& goal = a->GetMovement().goals[static_cast<int>(chain)];
            goalFrom(target, goal);
            goal.weight = std::clamp(weight.value_or(1.0f), 0.0f, 1.0f);
        };
        objectType["ClearIKTarget"] = [self](const ObjectRef& r, sol::optional<std::string> chainName)
        {
            GameObject* a = self->AnimatedOf(r);
            if (!a) return;
            IKChain chain;
            if (!chainName)
            {
                for (LocomotionRuntime::Goal& g : a->GetMovement().goals) g.active = false;
            }
            else if (IKChainFromName(*chainName, chain))
            {
                a->GetMovement().goals[static_cast<int>(chain)].active = false;
            }
        };

        // ---- Vida e dano ----
        objectType["HasHealth"] = [self](const ObjectRef& r) { return self->Resolve(r).HasHealth(); };
        objectType["AddHealth"] = [self](const ObjectRef& r, sol::optional<float> maxHealth)
        {
            GameObject& object = self->Resolve(r);
            HealthSettings settings = object.GetHealth();
            if (maxHealth) settings.maxHealth = std::max(0.01f, *maxHealth);
            object.AddHealth(settings);
        };
        // obj:Damage(10, quem) -> dano aplicado (0 = invulneravel, morto, mesmo time ou sem Vida)
        objectType["Damage"] = [self](const ObjectRef& r, float amount, sol::optional<ObjectRef> source)
        {
            GameObject& object = self->Resolve(r);
            GameObject* from = source ? &self->Resolve(*source) : nullptr;
            return self->scene->Damage(object, amount, from);
        };
        objectType["Heal"] = [self](const ObjectRef& r, float amount, sol::optional<ObjectRef> source)
        {
            GameObject* from = source ? &self->Resolve(*source) : nullptr;
            return self->scene->Heal(self->Resolve(r), amount, from);
        };
        objectType["Revive"] = [self](const ObjectRef& r) { return self->scene->Revive(self->Resolve(r)); };
        objectType["health"] = sol::property(
            [self](const ObjectRef& r) { const GameObject& o = self->Resolve(r); return o.HasHealth() ? o.GetHealthState().current : 0.0f; },
            [self](const ObjectRef& r, float value)
            {
                GameObject& o = self->Resolve(r);
                if (!o.HasHealth()) return;
                o.GetHealthState().current = std::clamp(value, 0.0f, o.GetHealth().maxHealth);
            });
        objectType["maxHealth"] = sol::property(
            [self](const ObjectRef& r) { const GameObject& o = self->Resolve(r); return o.HasHealth() ? o.GetHealth().maxHealth : 0.0f; },
            [self](const ObjectRef& r, float value)
            {
                GameObject& o = self->Resolve(r);
                if (!o.HasHealth()) return;
                o.GetHealth().maxHealth = std::max(0.01f, value);
                o.GetHealthState().current = std::min(o.GetHealthState().current, o.GetHealth().maxHealth);
            });
        objectType["isDead"] = sol::property([self](const ObjectRef& r) { return self->Resolve(r).IsDead(); });
        objectType["team"] = sol::property(
            [self](const ObjectRef& r) { return self->Resolve(r).GetHealth().team; },
            [self](const ObjectRef& r, int team) { self->Resolve(r).GetHealth().team = team; });

        // ---- Percepcao ----
        // obj:CanSee(alvo, distancia, angulo, alturaOlhos) -> vê?, distancia
        objectType["CanSee"] = [self](const ObjectRef& r, const ObjectRef& target, sol::optional<float> distance, sol::optional<float> angle,
                                      sol::optional<float> eyeHeight)
        {
            SightSettings sight;
            if (distance) sight.distance = *distance;
            if (angle) sight.angle = *angle;
            if (eyeHeight) sight.eyeHeight = *eyeHeight;
            float measured = 0.0f;
            const bool sees = self->scene->CanSee(self->Resolve(r), self->Resolve(target), sight, &measured);
            return std::make_tuple(sees, measured);
        };

        // ---- Navegacao ----
        objectType["HasNavAgent"] = [self](const ObjectRef& r) { return self->Resolve(r).HasNavAgent(); };
        objectType["AddNavAgent"] = [self](const ObjectRef& r, sol::optional<float> speed)
        {
            GameObject& object = self->Resolve(r);
            NavAgentSettings settings = object.GetNavAgent();
            if (speed) settings.speed = *speed;
            object.AddNavAgent(settings);
        };
        // obj:MoveTo(Vec3 ou outro objeto) -> achou caminho?
        objectType["MoveTo"] = [self](const ObjectRef& r, const sol::object& where)
        {
            GameObject& object = self->Resolve(r);
            Vector3 destination;

            if (where.is<Vector3>()) destination = where.as<Vector3>();
            else if (where.is<ObjectRef>()) destination = self->Resolve(where.as<ObjectRef>()).GetWorldPosition();
            else throw sol::error("MoveTo: use um Vec3 ou um objeto");

            if (!object.HasNavAgent())
            {
                throw sol::error("MoveTo: '" + std::string(object.GetName()) + "' nao tem Agente de navegacao (obj:AddNavAgent())");
            }

            return self->scene->MoveTo(object, destination);
        };
        objectType["StopMoving"] = [self](const ObjectRef& r) { self->scene->StopAgent(self->Resolve(r)); };
        objectType["isMoving"] = sol::property([self](const ObjectRef& r)
        {
            const GameObject& o = self->Resolve(r);
            return o.HasNavAgent() && o.GetNavAgentState().moving;
        });
        objectType["moveSpeed"] = sol::property(
            [self](const ObjectRef& r) { return self->Resolve(r).GetNavAgent().speed; },
            [self](const ObjectRef& r, float speed) { self->Resolve(r).GetNavAgent().speed = std::max(0.0f, speed); });
        // Metros que faltam pelo caminho (0 = parado).
        objectType["RemainingDistance"] = [self](const ObjectRef& r)
        {
            const GameObject& o = self->Resolve(r);
            if (!o.HasNavAgent() || !o.GetNavAgentState().moving) return 0.0f;
            const NavAgentState& state = o.GetNavAgentState();
            Vector3 at = o.GetWorldPosition();
            float total = 0.0f;

            for (size_t i = state.next; i < state.path.size(); ++i)
            {
                const Vector3 d(state.path[i].x - at.x, 0.0f, state.path[i].z - at.z);
                total += d.Length();
                at = state.path[i];
            }

            return total;
        };
    }

    void ScriptSystem::Impl::BindGameplay()
    {
        Impl* self = this;
        sol::table api = lua.create_named_table("Gameplay");

        // Usado pela base das mecanicas (self:Emit).
        api.set_function("_Emit", [self](sol::table instance, const std::string& event, sol::optional<sol::object> argument)
        {
            const double id = instance.get_or("__vx_object", 0.0);
            const int mechanic = instance.get_or("__vx_mechanic", -1);
            self->Emit(static_cast<std::uint64_t>(id), mechanic, event, argument ? *argument : sol::make_object(self->lua, sol::lua_nil));
        });

        // ---- Navegacao da cena ----
        sol::table nav = lua.create_named_table("Navigation");
        nav.set_function("Build", [self]() { return self->scene->BuildNavigation(); });
        nav.set_function("IsBuilt", [self]() { return self->scene->GetNavigation().IsBuilt(); });
        nav.set_function("IsWalkable", [self](const Vector3& point)
        {
            self->scene->EnsureNavigation();
            return self->scene->GetNavigation().IsWalkable(point);
        });
        nav.set_function("ClosestPoint", [self](const Vector3& point, sol::optional<float> maxDistance) -> sol::object
        {
            Vector3 out;
            if (!self->scene->EnsureNavigation() || !self->scene->GetNavigation().ClosestWalkable(point, out, maxDistance ? *maxDistance : 3.0f))
                return sol::make_object(self->lua, sol::lua_nil);
            return sol::make_object(self->lua, out);
        });
        // Navigation.FindPath(de, para) -> lista de Vec3 ou nil
        nav.set_function("FindPath", [self](const Vector3& from, const Vector3& to) -> sol::object
        {
            std::vector<Vector3> path;
            if (!self->scene->EnsureNavigation() || !self->scene->GetNavigation().FindPath(from, to, path))
                return sol::make_object(self->lua, sol::lua_nil);
            sol::table list = self->lua.create_table();
            for (size_t i = 0; i < path.size(); ++i) list[i + 1] = path[i];
            return list;
        });

        // Todos os objetos com uma mecanica (ex.: o jogador com "Inventário").
        api.set_function("FindWithMechanic", [self](const std::string& type)
        {
            sol::table result = self->lua.create_table();
            int index = 1;

            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = self->scene->GetGameObject(i);

                if (object && object->IsActiveInHierarchy() && object->FindMechanic(type))
                {
                    result[index++] = self->Ref(*object);
                }
            }

            return result;
        });

        // Todos os objetos ativos com Vida (alvos de dano, cura, mira).
        api.set_function("FindWithHealth", [self]()
        {
            sol::table result = self->lua.create_table();
            int index = 1;

            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = self->scene->GetGameObject(i);
                if (object && object->IsActiveInHierarchy() && object->HasHealth()) result[index++] = self->Ref(*object);
            }

            return result;
        });

        // Base das mecanicas: o que todas tem (alem do que o script define).
        lua.script(R"LUA(
__VertexMechanicBase = {}

-- Avisa um evento: as outras mecanicas do objeto ouvem (OnMechanicEvent)
-- e as conexoes do inspetor chamam as acoes nos alvos.
function __VertexMechanicBase:Emit(event, value)
    Gameplay._Emit(self, event, value)
end

-- A tabela de outra mecanica deste mesmo objeto (ou nil).
function __VertexMechanicBase:Sibling(name)
    return self.object:GetMechanic(name)
end

-- O objeto mais perto que tem a mecanica 'name' (dentro de 'maxDistance', se dado).
function __VertexMechanicBase:Nearest(name, maxDistance)
    local best, bestDistance = nil, maxDistance or math.huge
    local here = self.object.worldPosition
    for _, other in ipairs(Gameplay.FindWithMechanic(name)) do
        if other ~= self.object then
            local d = (other.worldPosition - here):Length()
            if d <= bestDistance then best, bestDistance = other, d end
        end
    end
    return best, bestDistance
end

-- Quem usa a mecanica (o "jogador"): o objeto chamado 'name' ou, sem nome,
-- o mais perto que tem Inventario (ou se chama "Jogador"). nil se estiver
-- mais longe que 'maxDistance'.
function __VertexMechanicBase:FindActor(name, maxDistance)
    local here = self.object.worldPosition
    local function distanceTo(other)
        if other and other:IsValid() and other.active and other ~= self.object then
            local d = (other.worldPosition - here):Length()
            if not maxDistance or d <= maxDistance then return d end
        end
        return nil
    end
    if name and name ~= "" then
        local other = Scene.Find(name)
        if distanceTo(other) then return other end
        return nil
    end
    local best, bestDistance = nil, math.huge
    for _, other in ipairs(Gameplay.FindWithMechanic("Inventário")) do
        local d = distanceTo(other)
        if d and d < bestDistance then best, bestDistance = other, d end
    end
    if not best then
        local player = Scene.Find("Jogador")
        if distanceTo(player) then best = player end
    end
    return best
end
)LUA", "@VertexMechanicBase");
    }

    void ScriptSystem::Impl::BindCamera()
    {
        Impl* self = this;

        sol::usertype<CameraRef> cameraType = lua.new_usertype<CameraRef>("Camera",
            sol::no_constructor,
            "position", sol::property(
                [self](const CameraRef&) { return self->scene->GetCamera().GetPosition(); },
                [self](const CameraRef&, const Vector3& v) { self->scene->GetCamera().SetPosition(v); }),
            "rotation", sol::property(
                [self](const CameraRef&)
                {
                    const Vector3 r = self->scene->GetCamera().GetRotation();
                    return Vector3(ToDegrees(r.x), ToDegrees(r.y), 0.0f);
                },
                [self](const CameraRef&, const Vector3& v)
                {
                    self->scene->GetCamera().SetRotation(Vector3(ToRadians(v.x), ToRadians(v.y), 0.0f));
                }),
            "forward", sol::readonly_property([self](const CameraRef&) { return self->scene->GetCamera().GetForward(); }),
            "right", sol::readonly_property([self](const CameraRef&) { return self->scene->GetCamera().GetRight(); }),
            "up", sol::readonly_property([self](const CameraRef&) { return self->scene->GetCamera().GetUp(); }),
            "fov", sol::property(
                [self](const CameraRef&) { return self->scene->GetCamera().GetFOV(); },
                [self](const CameraRef&, float v) { self->scene->GetCamera().SetFOV(v); }),
            "LookAt", [self](const CameraRef&, const Vector3& target) { self->scene->GetCamera().LookAt(target); },

            // Raio que sai da camera por um ponto da tela (pixels).
            "ScreenRay", [self](const CameraRef&, float x, float y)
            {
                float width = 0.0f, height = 0.0f;
                self->ViewSize(width, height);
                const float nx = width > 0.0f ? 2.0f * x / width - 1.0f : 0.0f;
                const float ny = height > 0.0f ? 1.0f - 2.0f * y / height : 0.0f;
                return self->scene->GetCamera().GetRayDirection(nx, ny);
            });

        // Scene.camera:WorldToScreen(posicao) -> x, y (pixels da tela do jogo), visivel
        // (barra de vida em cima do inimigo, nome em cima do jogador...).
        cameraType["WorldToScreen"] = [self](const CameraRef&, const Vector3& point)
        {
            float width = 0.0f, height = 0.0f;
            self->ViewSize(width, height);
            const Camera& camera = self->scene->GetCamera();
            const Matrix4 clip = camera.GetProjectionMatrix() * camera.GetViewMatrix();
            const float* m = clip.Data();
            const float x = m[0] * point.x + m[4] * point.y + m[8] * point.z + m[12];
            const float y = m[1] * point.x + m[5] * point.y + m[9] * point.z + m[13];
            const float w = m[3] * point.x + m[7] * point.y + m[11] * point.z + m[15];

            if (w <= 1e-4f)
            {
                return std::make_tuple(0.0f, 0.0f, false);   // atras da camera
            }

            const float sx = (x / w * 0.5f + 0.5f) * width;
            const float sy = (1.0f - (y / w * 0.5f + 0.5f)) * height;
            const bool visible = sx >= 0.0f && sy >= 0.0f && sx <= width && sy <= height;
            return std::make_tuple(sx, sy, visible);
        };
    }

    void ScriptSystem::Impl::BindScene()
    {
        Impl* self = this;
        sol::table api = lua.create_named_table("Scene");

        api["camera"] = CameraRef{ this };

        api.set_function("Find", [self](const std::string& name) { return self->RefOrNil(self->scene->FindGameObject(name.c_str())); });

        // Visual da cena: nevoa, exposicao e brilho do ceu (dia/noite, cavernas).
        api.set_function("SetFog", [self](bool enabled, sol::optional<float> start, sol::optional<float> end, sol::optional<Vector3> color)
        {
            FogSettings& fog = self->scene->GetFog();
            fog.enabled = enabled;
            if (start) fog.start = *start;
            if (end) fog.end = *end;
            if (color) fog.color = *color;
        });
        // Altura do chao de terreno em (x, z) do mundo (nil fora de qualquer terreno).
        api.set_function("TerrainHeight", [self](float x, float z, sol::this_state state) -> sol::object
        {
            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                const GameObject* object = self->scene->GetGameObject(i);
                float y = 0.0f;

                if (object && object->IsActiveInHierarchy() && object->GetTerrainHeight(x, z, y))
                {
                    return sol::make_object(state, y);
                }
            }

            return sol::lua_nil;
        });
        // Camada pintada do chao em (x, z) do mundo: 1 a 8 (som de passos,
        // atrito, poeira...). nil fora de terreno, num buraco ou sem camadas.
        api.set_function("TerrainLayer", [self](float x, float z, sol::this_state state) -> sol::object
        {
            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                const GameObject* object = self->scene->GetGameObject(i);

                if (object && object->IsActiveInHierarchy() && object->HasTerrain())
                {
                    const int layer = object->GetTerrainLayerAt(x, z);

                    if (layer >= 0)
                    {
                        return sol::make_object(state, layer + 1);
                    }
                }
            }

            return sol::lua_nil;
        });
        // Altura da superficie da agua em (x, z) (sem as ondas); nil fora da agua.
        // Ex.: if y < Scene.WaterHeight(x, z) then -- esta molhado
        api.set_function("WaterHeight", [self](float x, float z, sol::this_state state) -> sol::object
        {
            bool found = false;
            float best = 0.0f;

            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                const GameObject* object = self->scene->GetGameObject(i);
                float y = 0.0f;

                if (object && object->IsActiveInHierarchy() && object->GetWaterHeight(x, z, y) && (!found || y > best))
                {
                    best = y;
                    found = true;
                }
            }

            if (found) return sol::make_object(state, best);
            return sol::lua_nil;
        });
        api.set_function("SetExposure", [self](float exposure) { self->scene->GetPostProcess().exposure = std::max(exposure, 0.0f); });
        api.set_function("SetSkyIntensity", [self](float intensity) { self->scene->GetSky().intensity = std::max(intensity, 0.0f); });
        // Ceu fisico: hora do dia (0 a 24). Ex.: Scene.SetTimeOfDay(18.5) -- por do sol
        api.set_function("SetTimeOfDay", [self](float hours)
        {
            float h = std::fmod(hours, 24.0f);
            if (h < 0.0f) h += 24.0f;
            self->scene->GetSky().timeOfDay = h;
            self->scene->ApplySkyTime();
        });
        api.set_function("GetTimeOfDay", [self]() { return self->scene->GetSky().timeOfDay; });
        api.set_function("SetTimeSpeed", [self](float hoursPerMinute) { self->scene->GetSky().timeSpeed = hoursPerMinute; });
        api.set_function("SetClouds", [self](float cover) { self->scene->GetSky().clouds = std::clamp(cover, 0.0f, 1.0f); });
        api.set_function("IsNight", [self]()
        {
            return self->scene->GetSky().mode == SkyMode::Physical && SkyModel::ComputeSun(self->scene->GetSky()).night;
        });

        api.set_function("FindAll", [self](const std::string& name)
        {
            sol::table list = self->lua.create_table();
            int index = 1;

            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                GameObject* object = self->scene->GetGameObject(i);

                if (object && name == object->GetName())
                {
                    list[index++] = self->Ref(*object);
                }
            }

            return list;
        });

        api.set_function("Create", [self](sol::optional<std::string> name)
        {
            GameObject& object = self->scene->CreateGameObject(name ? name->c_str() : "Objeto");
            return self->Ref(object);
        });

        api.set_function("CreatePrimitive", [self](const std::string& kind, sol::optional<std::string> name)
        {
            const std::string type = Lower(kind);
            GameObject& object = self->scene->CreateGameObject(name ? name->c_str() : kind.c_str());

            if (type == "cube") { object.SetPrimitive(MeshSource::Cube()); object.FitBoxColliderToMesh(); }
            else if (type == "sphere") { object.SetPrimitive(MeshSource::Sphere()); object.FitSphereColliderToMesh(); }
            else if (type == "plane") { object.SetPrimitive(MeshSource::Plane(10.0f)); object.SetBoxCollider(Vector3(5.0f, 0.05f, 5.0f), Vector3(0.0f, -0.05f, 0.0f)); }
            else throw std::runtime_error("CreatePrimitive: use \"cube\", \"sphere\" ou \"plane\"");

            return self->Ref(object);
        });

        api.set_function("Spawn", [self](const std::string& path, sol::optional<Vector3> position) -> sol::object
        {
            if (!self->services.assets)
            {
                throw std::runtime_error("Scene.Spawn nao esta disponivel aqui");
            }

            GameObject* root = nullptr;

            if (AssetCache::IsModelFile(path))
            {
                root = self->services.assets->SpawnModel(*self->scene, path, BaseName(path).c_str());
            }
            else
            {
                root = SceneSerializer::InstantiatePrefab(*self->scene, path, *self->services.assets);
            }

            if (!root)
            {
                throw std::runtime_error("Scene.Spawn: nao foi possivel abrir " + path);
            }

            if (position)
            {
                root->GetTransform().position = *position;
            }

            self->RebuildLive();
            return sol::make_object(self->lua, self->Ref(*root));
        });

        api.set_function("Destroy", [self](sol::object target)
        {
            if (target.is<ObjectRef>())
            {
                if (GameObject* object = self->Find(target.as<ObjectRef>().id))
                {
                    self->scene->DestroyGameObject(object);
                    self->RebuildLive();
                }
            }
        });

        api.set_function("Raycast", [self](const Vector3& origin, const Vector3& direction, sol::optional<float> maxDistance, sol::optional<ObjectRef> ignore) -> sol::object
        {
            RaycastHit hit;
            const GameObject* skip = ignore ? self->Find(ignore->id) : nullptr;

            if (!self->scene->Raycast(origin, direction.Normalized(), maxDistance ? *maxDistance : 1000.0f, hit, skip) || !hit.object)
            {
                return sol::make_object(self->lua, sol::lua_nil);
            }

            sol::table result = self->lua.create_table();
            result["object"] = self->Ref(*hit.object);
            result["point"] = hit.point;
            result["normal"] = hit.normal;
            result["distance"] = hit.distance;
            return result;
        });

        api.set_function("OverlapSphere", [self](const Vector3& center, float radius)
        {
            sol::table list = self->lua.create_table();
            int index = 1;

            for (GameObject* object : self->scene->OverlapSphere(center, radius))
            {
                list[index++] = self->Ref(*object);
            }

            return list;
        });

        api.set_function("Load", [self](const std::string& path)
        {
            if (self->services.loadScene)
            {
                self->services.loadScene(path);
            }
        });

        sol::table game = lua.create_named_table("Game");

        game.set_function("Quit", [self]()
        {
            if (self->services.quit)
            {
                self->services.quit();
            }
        });

        // Aviso no meio da tela: Game.Message("Porta aberta!", 2.5)
        game.set_function("Message", [self](const std::string& text, sol::optional<float> seconds)
        {
            self->messageText = text;
            self->messageDuration = std::clamp(seconds.value_or(2.5f), 0.1f, 60.0f);
            self->messageTime = self->messageDuration;
        });
        game.set_function("LoadScene", [self](const std::string& path)
        {
            if (self->services.loadScene)
            {
                self->services.loadScene(path);
            }
        });

        // Tabela livre para guardar dados entre objetos e cenas (pontos, vidas).
        game["data"] = lua.create_table();

        // Pausa: o tempo do jogo para (fisica, animacoes, particulas e o dt
        // dos scripts); a interface e o Input continuam funcionando.
        game.set_function("SetPaused", [self](bool paused) { self->timeScale = paused ? 0.0f : 1.0f; });
        game.set_function("IsPaused", [self]() { return self->timeScale <= 0.0f; });

        game.set_function("SetFullscreen", [self](bool fullscreen)
        {
            if (self->services.setFullscreen) self->services.setFullscreen(fullscreen);
        });
        game.set_function("IsFullscreen", [self]() { return self->services.isFullscreen && self->services.isFullscreen(); });

        sol::table time = lua["Time"];
        time.set_function("SetScale", [self](float scale) { self->timeScale = std::clamp(scale, 0.0f, 10.0f); });
        time.set_function("GetScale", [self]() { return self->timeScale; });

        BindSave();
    }

    // ---------------------------------------------------------------
    // Save game: tabelas Lua <-> JSON
    // ---------------------------------------------------------------
    namespace
    {
        using SaveJson = nlohmann::json;

        SaveJson LuaToJson(const sol::object& value, int depth)
        {
            if (depth > 32)
            {
                throw std::runtime_error("Save: tabela funda demais (ou um ciclo)");
            }

            switch (value.get_type())
            {
            case sol::type::lua_nil:
            case sol::type::none:
                return nullptr;
            case sol::type::boolean:
                return value.as<bool>();
            case sol::type::number:
            {
                const double number = value.as<double>();
                if (std::floor(number) == number && std::fabs(number) < 9.0e15) return static_cast<long long>(number);
                return number;
            }
            case sol::type::string:
                return value.as<std::string>();
            case sol::type::userdata:
                if (value.is<Vector3>())
                {
                    const Vector3 v = value.as<Vector3>();
                    return SaveJson{ { "$vec3", { v.x, v.y, v.z } } };
                }
                throw std::runtime_error("Save: so da para guardar numeros, textos, true/false, Vec3 e tabelas");
            case sol::type::table:
            {
                sol::table table = value.as<sol::table>();

                // Lista (1, 2, 3...) vira lista; o resto vira objeto com chaves de texto.
                size_t count = 0;
                bool sequence = true;

                for (auto& entry : table)
                {
                    ++count;
                    if (!entry.first.is<double>()) sequence = false;
                }

                if (sequence && count > 0)
                {
                    for (size_t i = 1; i <= count; ++i)
                    {
                        if (table[i].get_type() == sol::type::lua_nil) { sequence = false; break; }
                    }
                }

                if (sequence && count > 0)
                {
                    SaveJson list = SaveJson::array();
                    for (size_t i = 1; i <= count; ++i) list.push_back(LuaToJson(table[i], depth + 1));
                    return list;
                }

                SaveJson object = SaveJson::object();

                for (auto& entry : table)
                {
                    std::string key;

                    if (entry.first.is<std::string>()) key = entry.first.as<std::string>();
                    else if (entry.first.is<double>())
                    {
                        std::ostringstream text;
                        text << entry.first.as<double>();
                        key = text.str();
                    }
                    else continue;

                    if (entry.second.get_type() == sol::type::function) continue;
                    object[key] = LuaToJson(entry.second, depth + 1);
                }

                return object;
            }
            default:
                throw std::runtime_error("Save: funcoes e objetos da cena nao podem ser guardados");
            }
        }

        sol::object JsonToLua(const SaveJson& json, sol::state_view lua)
        {
            if (json.is_boolean()) return sol::make_object(lua, json.get<bool>());
            if (json.is_number_integer()) return sol::make_object(lua, json.get<long long>());
            if (json.is_number()) return sol::make_object(lua, json.get<double>());
            if (json.is_string()) return sol::make_object(lua, json.get<std::string>());

            if (json.is_array())
            {
                sol::table list = lua.create_table();
                int index = 1;
                for (const auto& item : json) list[index++] = JsonToLua(item, lua);
                return list;
            }

            if (json.is_object())
            {
                auto vec = json.find("$vec3");

                if (json.size() == 1 && vec != json.end() && vec->is_array() && vec->size() == 3)
                {
                    return sol::make_object(lua, Vector3((*vec)[0].get<float>(), (*vec)[1].get<float>(), (*vec)[2].get<float>()));
                }

                sol::table table = lua.create_table();
                for (auto it = json.begin(); it != json.end(); ++it) table[it.key()] = JsonToLua(it.value(), lua);
                return table;
            }

            return sol::lua_nil;
        }

        bool ValidSlot(const std::string& slot)
        {
            if (slot.empty() || slot.size() > 64) return false;

            for (char c : slot)
            {
                const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
                if (!ok) return false;
            }

            return true;
        }
    }

    std::string ScriptSystem::Impl::SavePath(const std::string& slot) const
    {
        if (!ValidSlot(slot))
        {
            throw std::runtime_error("Save: nome de save invalido '" + slot + "' (use letras, numeros, _ e -)");
        }

        std::string folder = services.saveFolder ? services.saveFolder() : std::string();

        if (folder.empty())
        {
            folder = "Saves";
        }

        if (folder.back() != '/' && folder.back() != '\\')
        {
            folder += '/';
        }

        return folder + slot + ".vsave";
    }

    void ScriptSystem::Impl::BindSave()
    {
        Impl* self = this;
        sol::table api = lua.create_named_table("Save");
        saveData = lua.create_table();

        // Dados do save atual (na memoria; Write grava no disco).
        api.set_function("Set", [self](const std::string& key, sol::object value)
        {
            LuaToJson(value, 0); // confere se da para guardar (erro claro agora, nao no Write)
            self->saveData[key] = value;
        });
        api.set_function("Get", [self](const std::string& key, sol::object fallback) -> sol::object
        {
            sol::object value = self->saveData[key];
            return value.get_type() == sol::type::lua_nil ? fallback : value;
        });
        api.set_function("Has", [self](const std::string& key) { return self->saveData[key].get_type() != sol::type::lua_nil; });
        api.set_function("Remove", [self](const std::string& key) { self->saveData[key] = sol::lua_nil; });
        api.set_function("Clear", [self]() { self->saveData = self->lua.create_table(); });

        auto writeJson = [self](const std::string& slot, const SaveJson& data)
        {
            const std::string path = self->SavePath(slot);
            std::error_code error;
            std::filesystem::create_directories(Utf8Path(path).parent_path(), error);

            SaveJson root;
            FileVersion::Stamp(root, "vertex-save");
            root["data"] = data;

            // Grava num temporario e troca: um crash no meio nao estraga o save antigo.
            const std::string temporary = path + ".tmp";
            {
                std::ofstream file(Utf8Path(temporary), std::ios::binary | std::ios::trunc);
                if (!file) return false;
                file << root.dump(2);
                if (!file) return false;
            }

            std::filesystem::rename(Utf8Path(temporary), Utf8Path(path), error);

            if (error)
            {
                std::filesystem::remove(Utf8Path(path), error);
                std::filesystem::rename(Utf8Path(temporary), Utf8Path(path), error);
            }

            if (!error) std::cout << "Save gravado: " << path << "\n";
            return !error;
        };

        auto readJson = [self](const std::string& slot, SaveJson& out)
        {
            std::ifstream file(Utf8Path(self->SavePath(slot)), std::ios::binary);
            if (!file) return false;

            std::stringstream text;
            text << file.rdbuf();
            SaveJson root = SaveJson::parse(text.str(), nullptr, false);

            if (root.is_discarded() || !root.is_object() || root.value("format", "") != "vertex-save")
            {
                std::cerr << "Save: arquivo invalido: " << self->SavePath(slot) << "\n";
                return false;
            }

            // Save de uma versao antiga do jogo/engine: converte para o formato atual.
            const FileVersion::Result version = FileVersion::Upgrade("vertex-save", root);
            if (!version.ok)
            {
                std::cerr << "Save: " << version.error << "\n";
                return false;
            }

            out = root.contains("data") ? root["data"] : SaveJson::object();
            return true;
        };

        api.set_function("Write", [self, writeJson](sol::optional<std::string> slot)
        {
            return writeJson(slot.value_or("auto"), LuaToJson(self->saveData, 0));
        });
        api.set_function("Read", [self, readJson](sol::optional<std::string> slot)
        {
            SaveJson data;
            if (!readJson(slot.value_or("auto"), data)) return false;
            sol::object table = JsonToLua(data, self->lua);
            self->saveData = table.is<sol::table>() ? table.as<sol::table>() : self->lua.create_table();
            return true;
        });

        // Tabelas avulsas (opcoes, recordes) sem mexer no save atual.
        api.set_function("WriteTable", [writeJson](const std::string& slot, sol::table table)
        {
            return writeJson(slot, LuaToJson(table, 0));
        });
        api.set_function("ReadTable", [self, readJson](const std::string& slot) -> sol::object
        {
            SaveJson data;
            if (!readJson(slot, data)) return sol::lua_nil;
            return JsonToLua(data, self->lua);
        });

        api.set_function("Exists", [self](sol::optional<std::string> slot)
        {
            std::error_code error;
            return std::filesystem::exists(Utf8Path(self->SavePath(slot.value_or("auto"))), error);
        });
        api.set_function("Delete", [self](sol::optional<std::string> slot)
        {
            std::error_code error;
            return std::filesystem::remove(Utf8Path(self->SavePath(slot.value_or("auto"))), error);
        });
        api.set_function("List", [self]()
        {
            sol::table list = self->lua.create_table();
            const std::string folder = FromUtf8Path(Utf8Path(self->SavePath("x")).parent_path());
            std::error_code error;
            std::vector<std::string> names;

            for (std::filesystem::directory_iterator it(Utf8Path(folder), error), end; !error && it != end; it.increment(error))
            {
                if (it->path().extension() == ".vsave") names.push_back(FromUtf8Path(it->path().stem()));
            }

            std::sort(names.begin(), names.end());
            int index = 1;
            for (const std::string& name : names) list[index++] = name;
            return list;
        });
    }

    void ScriptSystem::Impl::BindInput()
    {
        Impl* self = this;
        sol::table api = lua.create_named_table("Input");

        api.set_function("IsKeyDown", [self](const std::string& key) { return self->KeyDown(key); });
        api.set_function("WasKeyPressed", [self](const std::string& key)
        {
            return self->services.input && self->services.input->WasKeyPressed(self->Key(key));
        });
        api.set_function("WasKeyReleased", [self](const std::string& key)
        {
            return self->services.input && self->services.input->WasKeyReleased(self->Key(key));
        });

        api.set_function("GetAxis", [self](const std::string& axis) { return self->Axis(axis); });

        api.set_function("IsMouseDown", [self](sol::optional<int> button)
        {
            return self->services.input && self->services.input->IsMouseButtonDown(button ? *button : 1);
        });
        api.set_function("WasMousePressed", [self](sol::optional<int> button)
        {
            return self->services.input && self->services.input->WasMouseButtonPressed(button ? *button : 1);
        });
        api.set_function("MousePosition", [self]()
        {
            float x = 0.0f, y = 0.0f;
            self->MousePosition(x, y);
            return std::make_tuple(x, y);
        });
        api.set_function("MouseDelta", [self]()
        {
            if (!self->services.input) return std::make_tuple(0.0f, 0.0f);
            return std::make_tuple(self->services.input->GetMouseDeltaX(), self->services.input->GetMouseDeltaY());
        });
        api.set_function("MouseWheel", [self]() { return self->services.input ? self->services.input->GetMouseWheel() : 0.0f; });

        // Controle (gamepad).
        api.set_function("HasGamepad", [self]() { return self->services.input && self->services.input->IsGamepadConnected(); });
        api.set_function("IsButtonDown", [self](const std::string& name)
        {
            const SDL_GamepadButton button = Button(name);
            return self->services.input && button != SDL_GAMEPAD_BUTTON_INVALID && self->services.input->IsGamepadButtonDown(button);
        });
        api.set_function("WasButtonPressed", [self](const std::string& name)
        {
            const SDL_GamepadButton button = Button(name);
            return self->services.input && button != SDL_GAMEPAD_BUTTON_INVALID && self->services.input->WasGamepadButtonPressed(button);
        });
        api.set_function("LeftStick", [self]()
        {
            if (!self->services.input) return std::make_tuple(0.0f, 0.0f);
            return std::make_tuple(self->services.input->GetGamepadLeftX(), self->services.input->GetGamepadLeftY());
        });
        api.set_function("RightStick", [self]()
        {
            if (!self->services.input) return std::make_tuple(0.0f, 0.0f);
            return std::make_tuple(self->services.input->GetGamepadRightX(), self->services.input->GetGamepadRightY());
        });
        api.set_function("Triggers", [self]()
        {
            if (!self->services.input) return std::make_tuple(0.0f, 0.0f);
            return std::make_tuple(self->services.input->GetGamepadLeftTrigger(), self->services.input->GetGamepadRightTrigger());
        });
        api.set_function("Rumble", [self](float low, float high, int milliseconds)
        {
            if (self->services.input) self->services.input->RumbleGamepad(low, high, milliseconds);
        });
    }

    void ScriptSystem::Impl::BindAudio()
    {
        Impl* self = this;
        sol::table api = lua.create_named_table("Audio");

        api.set_function("Play", [self](const std::string& path, sol::optional<float> volume, sol::optional<float> pitch)
        {
            return self->services.audio && self->services.audio->Play(path, volume ? *volume : 1.0f, pitch ? *pitch : 1.0f);
        });
        api.set_function("PlayAt", [self](const std::string& path, const Vector3& position, sol::optional<float> volume, sol::optional<float> pitch)
        {
            return self->services.audio && self->services.audio->PlayAt(path, position, volume ? *volume : 1.0f, pitch ? *pitch : 1.0f);
        });
        // Loop com pitch/volume ajustaveis (motor do carro): local id = Audio.Loop("motor.wav", 0.5)
        api.set_function("Loop", [self](const std::string& path, sol::optional<float> volume, sol::optional<float> pitch)
        {
            if (!self->services.audio) return 0;
            const int id = self->services.audio->PlayLoop(path, volume.value_or(1.0f), pitch.value_or(1.0f));
            if (id != 0) self->audioLoops.push_back(id);
            return id;
        });
        api.set_function("SetPitch", [self](int id, float pitch) { if (self->services.audio) self->services.audio->SetLoopPitch(id, pitch); });
        api.set_function("SetVolume", [self](int id, float volume) { if (self->services.audio) self->services.audio->SetLoopVolume(id, volume); });
        api.set_function("Stop", [self](int id)
        {
            if (self->services.audio) self->services.audio->StopLoop(id);
            self->audioLoops.erase(std::remove(self->audioLoops.begin(), self->audioLoops.end(), id), self->audioLoops.end());
        });
        api.set_function("PlayMusic", [self](const std::string& path, sol::optional<float> volume, sol::optional<bool> loop)
        {
            return self->services.audio && self->services.audio->PlayMusic(path, volume ? *volume : 0.5f, loop ? *loop : true);
        });
        api.set_function("StopMusic", [self]() { if (self->services.audio) self->services.audio->StopMusic(); });
        api.set_function("SetMusicPaused", [self](bool paused) { if (self->services.audio) self->services.audio->SetMusicPaused(paused); });

        // Volumes da tela de opcoes (0 a 1), separados para musica e efeitos.
        api.set_function("SetMusicVolume", [self](float v) { if (self->services.audio) self->services.audio->SetMusicChannelVolume(v); });
        api.set_function("SetEffectsVolume", [self](float v) { if (self->services.audio) self->services.audio->SetEffectsVolume(v); });
        api.set_function("SetMasterVolume", [self](float v) { if (self->services.audio) self->services.audio->SetMasterVolume(v); });
        api.set_function("GetMusicVolume", [self]() { return self->services.audio ? self->services.audio->GetMusicChannelVolume() : 1.0f; });
        api.set_function("GetEffectsVolume", [self]() { return self->services.audio ? self->services.audio->GetEffectsVolume() : 1.0f; });
        api.set_function("GetMasterVolume", [self]() { return self->services.audio ? self->services.audio->GetMasterVolume() : 1.0f; });
        api["supportsOgg"] = AudioSystem::SupportsOgg();
    }

    void ScriptSystem::Impl::BindUI()
    {
        Impl* self = this;
        sol::table api = lua.create_named_table("UI");

        auto color = [](sol::optional<Vector3> c, sol::optional<float> alpha)
        {
            const Vector3 rgb = c ? *c : Vector3(1.0f, 1.0f, 1.0f);
            return Color(rgb.x, rgb.y, rgb.z, alpha ? *alpha : 1.0f);
        };

        api.set_function("Width", [self]() { float w = 0.0f, h = 0.0f; self->ViewSize(w, h); return w; });
        api.set_function("Height", [self]() { float w = 0.0f, h = 0.0f; self->ViewSize(w, h); return h; });

        api.set_function("Text", [self, color](const std::string& text, float x, float y, sol::optional<float> size,
                                                 sol::optional<Vector3> rgb, sol::optional<float> alpha)
        {
            if (!self->services.ui || !self->services.font || !self->services.font->IsValid()) return;
            const float scale = (size ? *size : 24.0f) / self->services.font->GetSize();
            self->services.ui->TextShadowed(*self->services.font, text, x, y, color(rgb, alpha), scale);
        });

        api.set_function("TextCentered", [self, color](const std::string& text, float y, sol::optional<float> size,
                                                         sol::optional<Vector3> rgb, sol::optional<float> alpha)
        {
            if (!self->services.ui || !self->services.font || !self->services.font->IsValid()) return;
            float w = 0.0f, h = 0.0f;
            self->ViewSize(w, h);
            const float scale = (size ? *size : 24.0f) / self->services.font->GetSize();
            self->services.ui->TextCentered(*self->services.font, text, w * 0.5f, y, color(rgb, alpha), scale);
        });

        api.set_function("Measure", [self](const std::string& text, sol::optional<float> size)
        {
            if (!self->services.font || !self->services.font->IsValid()) return 0.0f;
            return self->services.font->MeasureWidth(text, (size ? *size : 24.0f) / self->services.font->GetSize());
        });

        api.set_function("Rect", [self, color](float x, float y, float width, float height, sol::optional<Vector3> rgb, sol::optional<float> alpha)
        {
            if (self->services.ui) self->services.ui->Rect(x, y, width, height, color(rgb, alpha));
        });

        // Itens de menu (mouse, teclado e controle). Ver UIWidgets.
        api.set_function("Button", [self](const std::string& text, float x, float y, float width, float height, sol::optional<float> size)
        {
            return self->widgets.Button(text, x, y, width, height, size.value_or(24.0f));
        });
        api.set_function("Toggle", [self](const std::string& text, bool value, float x, float y, float width, float height, sol::optional<float> size)
        {
            self->widgets.Toggle(text, value, x, y, width, height, size.value_or(24.0f));
            return value;
        });
        api.set_function("Slider", [self](const std::string& text, float value, float minimum, float maximum,
                                          float x, float y, float width, float height, sol::optional<float> size)
        {
            self->widgets.Slider(text, value, minimum, maximum, x, y, width, height, size.value_or(24.0f));
            return value;
        });
        api.set_function("Select", [self](const std::string& text, int index, sol::table options,
                                          float x, float y, float width, float height, sol::optional<float> size)
        {
            std::vector<std::string> list;

            for (size_t i = 1; i <= options.size(); ++i)
            {
                sol::object item = options[i];
                list.push_back(item.is<std::string>() ? item.as<std::string>() : std::string("?"));
            }

            int zeroBased = index - 1;   // Lua conta a partir de 1
            self->widgets.Select(text, zeroBased, list, x, y, width, height, size.value_or(24.0f));
            return zeroBased + 1;
        });
        api.set_function("Panel", [self](float x, float y, float width, float height) { self->widgets.Panel(x, y, width, height); });

        // Imagem do projeto (PNG/JPG) na tela: logo, icones, retratos.
        api.set_function("Image", [self](const std::string& path, float x, float y, float width, float height, sol::optional<float> alpha)
        {
            if (!self->services.ui || !self->services.assets) return;
            ::Texture* texture = self->services.assets->LoadTexture(path, true);
            if (texture) self->services.ui->Image(*texture, x, y, width, height, Color(1.0f, 1.0f, 1.0f, alpha.value_or(1.0f)));
        });
        // Telas de UI (.vui) feitas no Editor de UI.
        api.set_function("Clicked", [self](const std::string& name) { return self->uiClicked.count(name) > 0; });
        api.set_function("SetText", [self](const std::string& name, const std::string& text)
        {
            for (auto& item : self->uiTexts) if (item.first == name) { item.second = text; return; }
            self->uiTexts.emplace_back(name, text);
        });
        api.set_function("ClearText", [self](const std::string& name)
        {
            self->uiTexts.erase(std::remove_if(self->uiTexts.begin(), self->uiTexts.end(), [&](const auto& item) { return item.first == name; }),
                                self->uiTexts.end());
        });
        auto setScreen = [self](const std::string& path, bool show)
        {
            GameObject* found = nullptr;
            for (size_t i = 0; i < self->scene->GetGameObjectCount() && !found; ++i)
            {
                GameObject* candidate = self->scene->GetGameObject(i);
                if (candidate && candidate->GetUIScreen() == path) found = candidate;
            }
            if (!found && show)
            {
                found = &self->scene->CreateGameObject(("Tela: " + fs::path(path).stem().string()).c_str());
                found->SetUIScreen(path);
            }
            if (found) found->SetActive(show);
            if (show) self->widgets.FocusFirst();
        };
        api.set_function("Show", [setScreen](const std::string& path) { setScreen(path, true); });
        api.set_function("Hide", [setScreen](const std::string& path) { setScreen(path, false); });
        api.set_function("IsShown", [self](const std::string& path)
        {
            for (size_t i = 0; i < self->scene->GetGameObjectCount(); ++i)
            {
                const GameObject* candidate = self->scene->GetGameObject(i);
                if (candidate && candidate->GetUIScreen() == path && candidate->IsActiveInHierarchy()) return true;
            }
            return false;
        });
        api.set_function("BackPressed", [self]() { return self->widgets.BackPressed(); });
        api.set_function("FocusFirst", [self]() { self->widgets.FocusFirst(); });
    }

    // ------------------------------------------------------------ Movimento suave
    void ScriptSystem::Impl::BindTween()
    {
        Impl* self = this;

        auto easeFrom = [](const std::string& name) -> Ease
        {
            std::string n;
            for (unsigned char c : name) n += static_cast<char>(std::tolower(c));
            if (n == "suave" || n == "smooth") return Ease::Smooth;
            if (n == "linear") return Ease::Linear;
            if (n == "pular" || n == "step") return Ease::Step;
            if (n == "entrada" || n == "comecar devagar" || n == "in") return Ease::In;
            if (n == "saida" || n == "saída" || n == "terminar devagar" || n == "out") return Ease::Out;
            if (n == "voltar" || n == "passar e voltar" || n == "back") return Ease::Back;
            if (n == "mola" || n == "elastic") return Ease::Elastic;
            if (n == "quicar" || n == "bounce") return Ease::Bounce;
            throw std::runtime_error("curva desconhecida '" + name + "' (use suave, linear, entrada, saida, voltar, mola, quicar, pular)");
        };

        // Poe um passo no movimento (junto do ultimo, se pediram Junto()).
        auto add = [self](TweenRef& ref, TweenStep step) -> TweenRef&
        {
            Tween* tween = self->tweens.Find(ref.id);
            if (!tween) return ref;
            if (ref.join && !tween->groups.empty()) tween->groups.back().steps.push_back(std::move(step));
            else tween->groups.push_back({ { std::move(step) } });
            ref.join = false;
            return ref;
        };

        // Passo que mexe numa propriedade do alvo do movimento.
        auto property = [self](TweenRef& ref, TimelineProperty prop, int uiComponent) -> TweenStep
        {
            TweenStep step;
            if (ref.target == TweenRef::Target::Object || ref.target == TweenRef::Target::Camera)
            {
                step.kind = TweenStep::Kind::Property;
                step.object = ref.object;
                step.property = prop;
            }
            else if (ref.target == TweenRef::Target::UI)
            {
                step.kind = TweenStep::Kind::Custom;
                const std::string name = ref.name;
                step.get = [self, name, uiComponent](Vector3& out)
                {
                    const UIElementMotion& m = self->uiMotion[name];
                    out = uiComponent == 0 ? Vector3(m.dx, m.dy, 0.0f) : (uiComponent == 1 ? Vector3(m.alpha, 0, 0) : Vector3(m.scale, 0, 0));
                    return true;
                };
                step.set = [self, name, uiComponent](const Vector3& v)
                {
                    UIElementMotion& m = self->uiMotion[name];
                    if (uiComponent == 0) { m.dx = v.x; m.dy = v.y; }
                    else if (uiComponent == 1) m.alpha = std::clamp(v.x, 0.0f, 1.0f);
                    else m.scale = std::max(v.x, 0.0f);
                };
            }
            else
            {
                step.kind = TweenStep::Kind::Custom;
                std::shared_ptr<Vector3> value = ref.value;
                step.get = [value](Vector3& out) { out = *value; return true; };
                step.set = [value](const Vector3& v) { *value = v; };
            }
            return step;
        };

        // Destino: Vector3, ou numeros (x, y) na UI, ou um numero (escala, luz...).
        auto vectorArg = [](const sol::object& a, const sol::object& b, float& seconds, bool ui) -> Vector3
        {
            if (a.is<Vector3>()) return a.as<Vector3>();
            if (ui && a.is<float>() && b.is<float>()) { (void)seconds; return Vector3(a.as<float>(), b.as<float>(), 0.0f); }
            if (a.is<float>()) { const float n = a.as<float>(); return Vector3(n, n, n); }
            throw std::runtime_error("valor do movimento: use Vector3(x, y, z) (ou x, y na UI)");
        };

        auto move = [self, add, property, vectorArg](TweenRef& ref, TimelineProperty prop, bool relative, sol::variadic_args args) -> TweenRef&
        {
            const bool ui = ref.target == TweenRef::Target::UI;
            if (ref.target == TweenRef::Target::Camera)
                prop = prop == TimelineProperty::Rotation ? TimelineProperty::CameraRotation : TimelineProperty::CameraPosition;
            float seconds = 1.0f;
            Vector3 to;
            if (ui && args.size() >= 2 && args[0].is<float>() && args[1].is<float>())
            {
                to = Vector3(args[0].as<float>(), args[1].as<float>(), 0.0f);
                if (args.size() >= 3) seconds = args[2].as<float>();
            }
            else
            {
                if (args.size() < 1) throw std::runtime_error("Mover/Girar precisa do destino");
                to = vectorArg(args[0], args.size() > 1 ? args[1] : sol::object(), seconds, ui);
                if (args.size() >= 2) seconds = args[1].as<float>();
            }
            TweenStep step = property(ref, prop, 0);
            step.to = to;
            step.relative = relative;
            step.duration = std::max(seconds, 0.0f);
            (void)self;
            return add(ref, std::move(step));
        };

        auto single = [add, property](TweenRef& ref, TimelineProperty prop, int ui, float target, float seconds, bool opacity) -> TweenRef&
        {
            TweenStep step = property(ref, prop, ui);
            step.opacity = opacity && ref.target == TweenRef::Target::Object;
            step.to = Vector3(target, target, target);
            step.duration = std::max(seconds, 0.0f);
            return add(ref, std::move(step));
        };

        sol::usertype<TweenRef> type = lua.new_usertype<TweenRef>("Movimento", sol::no_constructor);

        auto mover = [move](TweenRef& r, sol::variadic_args a) -> TweenRef& { return move(r, TimelineProperty::Position, false, a); };
        auto moverPor = [move](TweenRef& r, sol::variadic_args a) -> TweenRef& { return move(r, TimelineProperty::Position, true, a); };
        auto girar = [move](TweenRef& r, sol::variadic_args a) -> TweenRef& { return move(r, TimelineProperty::Rotation, false, a); };
        auto girarPor = [move](TweenRef& r, sol::variadic_args a) -> TweenRef& { return move(r, TimelineProperty::Rotation, true, a); };
        auto escalar = [add, property, single](TweenRef& r, sol::object target, sol::optional<float> seconds) -> TweenRef&
        {
            if (r.target == TweenRef::Target::UI) return single(r, TimelineProperty::Scale, 2, target.as<float>(), seconds.value_or(1.0f), false);
            TweenStep step = property(r, TimelineProperty::Scale, 2);
            step.to = target.is<Vector3>() ? target.as<Vector3>() : Vector3(target.as<float>(), target.as<float>(), target.as<float>());
            step.duration = std::max(seconds.value_or(1.0f), 0.0f);
            return add(r, std::move(step));
        };
        auto cor = [add, property](TweenRef& r, const Vector3& color, sol::optional<float> seconds) -> TweenRef&
        {
            TweenStep step = property(r, TimelineProperty::Color, 0);
            step.to = color;
            step.duration = std::max(seconds.value_or(1.0f), 0.0f);
            return add(r, std::move(step));
        };
        auto luz = [single](TweenRef& r, float intensity, sol::optional<float> seconds) -> TweenRef&
        {
            return single(r, TimelineProperty::LightIntensity, 0, intensity, seconds.value_or(1.0f), false);
        };
        auto fadeTo = [single](TweenRef& r, float alpha, sol::optional<float> seconds) -> TweenRef&
        {
            return single(r, TimelineProperty::Position, 1, alpha, seconds.value_or(0.5f), true);
        };
        auto sumir = [fadeTo](TweenRef& r, sol::optional<float> seconds) -> TweenRef& { return fadeTo(r, 0.0f, seconds); };
        auto aparecer = [fadeTo](TweenRef& r, sol::optional<float> seconds) -> TweenRef& { return fadeTo(r, 1.0f, seconds); };
        auto zoom = [single](TweenRef& r, float fov, sol::optional<float> seconds) -> TweenRef&
        {
            return single(r, TimelineProperty::CameraFov, 0, fov, seconds.value_or(1.0f), false);
        };
        auto de = [add, property](TweenRef& r, sol::variadic_args args) -> TweenRef&
        {
            TweenStep step = property(r, r.target == TweenRef::Target::Camera ? TimelineProperty::CameraPosition : TimelineProperty::Position, 0);
            if (r.target == TweenRef::Target::UI && args.size() >= 2) step.to = Vector3(args[0].as<float>(), args[1].as<float>(), 0.0f);
            else if (args.size() >= 1 && args[0].is<Vector3>()) step.to = args[0].as<Vector3>();
            else if (args.size() >= 1) { const float n = args[0].as<float>(); step.to = Vector3(n, n, n); }
            step.instant = true;
            const bool wasJoin = r.join;
            r.join = true;   // "De" vale para o comeco do proximo passo, sem gastar tempo
            TweenRef& out = add(r, std::move(step));
            out.join = wasJoin;
            return out;
        };
        auto esperar = [add](TweenRef& r, float seconds) -> TweenRef&
        {
            TweenStep step;
            step.kind = TweenStep::Kind::Wait;
            step.duration = std::max(seconds, 0.0f);
            r.join = false;
            return add(r, std::move(step));
        };
        auto depois = [self, add](TweenRef& r, sol::protected_function fn) -> TweenRef&
        {
            TweenStep step;
            step.kind = TweenStep::Kind::Call;
            step.call = [self, fn]()
            {
                sol::protected_function_result result = fn();
                if (!result.valid())
                {
                    sol::error error = result;
                    self->Report(std::string("Suave: Depois: ") + error.what());
                }
            };
            r.join = false;
            return add(r, std::move(step));
        };
        auto curva = [self, easeFrom](TweenRef& r, const std::string& name) -> TweenRef&
        {
            const Ease ease = easeFrom(name);
            if (Tween* tween = self->tweens.Find(r.id))
                if (!tween->groups.empty())
                    for (TweenStep& step : tween->groups.back().steps) step.ease = ease;
            return r;
        };
        auto junto = [](TweenRef& r) -> TweenRef& { r.join = true; return r; };
        auto repetir = [self](TweenRef& r, sol::optional<int> times) -> TweenRef&
        {
            if (Tween* tween = self->tweens.Find(r.id)) tween->loops = times ? std::max(*times - 1, 0) : -1;
            return r;
        };
        auto vaiEVolta = [self](TweenRef& r, sol::optional<int> times) -> TweenRef&
        {
            if (Tween* tween = self->tweens.Find(r.id))
            {
                tween->pingPong = true;
                tween->loops = times ? std::max(*times - 1, 0) : -1;
            }
            return r;
        };
        auto tempoReal = [self](TweenRef& r) -> TweenRef&
        {
            if (Tween* tween = self->tweens.Find(r.id)) tween->unscaled = true;
            return r;
        };
        auto parar = [self](TweenRef& r) { self->tweens.Stop(r.id); };
        auto pausar = [self](TweenRef& r) -> TweenRef& { if (Tween* t = self->tweens.Find(r.id)) t->paused = true; return r; };
        auto continuar = [self](TweenRef& r) -> TweenRef& { if (Tween* t = self->tweens.Find(r.id)) t->paused = false; return r; };
        auto rodando = [self](TweenRef& r) { Tween* t = self->tweens.Find(r.id); return t != nullptr && !t->done; };

        type["Mover"] = mover;          type["MoveTo"] = mover;
        type["MoverPor"] = moverPor;    type["MoveBy"] = moverPor;
        type["Girar"] = girar;          type["RotateTo"] = girar;
        type["GirarPor"] = girarPor;    type["RotateBy"] = girarPor;
        type["Escalar"] = escalar;      type["ScaleTo"] = escalar;
        type["Cor"] = cor;              type["ColorTo"] = cor;
        type["Luz"] = luz;              type["LightTo"] = luz;
        type["Transparencia"] = fadeTo; type["FadeTo"] = fadeTo;
        type["Sumir"] = sumir;          type["FadeOut"] = sumir;
        type["Aparecer"] = aparecer;    type["FadeIn"] = aparecer;
        type["Zoom"] = zoom;
        type["De"] = de;                type["From"] = de;
        type["Esperar"] = esperar;      type["Wait"] = esperar;
        type["Depois"] = depois;        type["Then"] = depois;
        type["Curva"] = curva;          type["Ease"] = curva;
        type["Junto"] = junto;          type["With"] = junto;
        type["Repetir"] = repetir;      type["Loop"] = repetir;
        type["VaiEVolta"] = vaiEVolta;  type["PingPong"] = vaiEVolta;
        type["TempoReal"] = tempoReal;  type["Unscaled"] = tempoReal;
        type["Parar"] = parar;          type["Stop"] = parar;
        type["Pausar"] = pausar;        type["Pause"] = pausar;
        type["Continuar"] = continuar;  type["Resume"] = continuar;
        type["Rodando"] = rodando;      type["IsPlaying"] = rodando;

        auto create = [self](TweenRef::Target target) -> TweenRef
        {
            TweenRef ref;
            ref.impl = self;
            ref.target = target;
            ref.id = self->tweens.Create().id;
            return ref;
        };

        lua.set_function("_SuaveObjeto", [self, create](sol::object target) -> TweenRef
        {
            GameObject* object = nullptr;
            if (target.is<ObjectRef>()) object = &self->Resolve(target.as<ObjectRef>());
            else if (target.is<std::string>()) object = self->scene->FindGameObject(target.as<std::string>().c_str());
            if (!object) throw std::runtime_error("Suave: objeto não encontrado");
            TweenRef ref = create(TweenRef::Target::Object);
            ref.object = object->GetId();
            return ref;
        });
        lua.set_function("_SuaveUI", [create](const std::string& name) -> TweenRef
        {
            TweenRef ref = create(TweenRef::Target::UI);
            ref.name = name;
            return ref;
        });
        lua.set_function("_SuaveCamera", [create]() { return create(TweenRef::Target::Camera); });
        lua.set_function("_SuaveValor", [self, add, create](float from, float to, float seconds, sol::protected_function fn) -> TweenRef
        {
            TweenRef ref = create(TweenRef::Target::Value);
            ref.value = std::make_shared<Vector3>(from, 0.0f, 0.0f);
            std::shared_ptr<Vector3> value = ref.value;
            TweenStep step;
            step.kind = TweenStep::Kind::Custom;
            step.get = [value](Vector3& out) { out = *value; return true; };
            step.set = [self, value, fn](const Vector3& v)
            {
                *value = v;
                sol::protected_function_result result = fn(v.x);
                if (!result.valid())
                {
                    sol::error error = result;
                    self->Report(std::string("Suave.Valor: ") + error.what());
                }
            };
            step.to = Vector3(to, 0.0f, 0.0f);
            step.duration = std::max(seconds, 0.0f);
            add(ref, std::move(step));
            return ref;
        });
        lua.set_function("_SuaveParar", [self](sol::object target)
        {
            if (target.is<ObjectRef>()) self->tweens.StopObject(target.as<ObjectRef>().id);
            else if (target.is<std::string>())
            {
                const std::string name = target.as<std::string>();
                if (GameObject* object = self->scene->FindGameObject(name.c_str())) self->tweens.StopObject(object->GetId());
            }
        });
        lua.set_function("_SuaveQuantos", [self]() { return static_cast<int>(self->tweens.ActiveCount()); });

        lua.script(R"(
Suave = setmetatable({
    UI = function(nome) return _SuaveUI(nome) end,
    Camera = function() return _SuaveCamera() end,
    Valor = function(de, para, segundos, fn) return _SuaveValor(de, para, segundos, fn) end,
    Parar = function(alvo) _SuaveParar(alvo) end,
    Quantos = function() return _SuaveQuantos() end,
}, { __call = function(_, alvo) return _SuaveObjeto(alvo) end })
Tween = Suave
Suave.Value = Suave.Valor
Suave.Stop = Suave.Parar
)");
    }

    void ScriptSystem::Impl::Bind()
    {
        // Sem io (arquivos) e sem os.execute: script de jogo nao mexe no PC.
        lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table,
                           sol::lib::coroutine, sol::lib::utf8, sol::lib::os, sol::lib::debug);

        sol::table os = lua["os"];
        os["execute"] = sol::lua_nil;
        os["remove"] = sol::lua_nil;
        os["rename"] = sol::lua_nil;
        os["exit"] = sol::lua_nil;
        os["tmpname"] = sol::lua_nil;

        traceback = lua["debug"]["traceback"];

        // print / Log vao para o console (std::cout).
        Impl* self = this;
        auto log = [self](sol::variadic_args args)
        {
            sol::function tostring = self->lua["tostring"];
            std::string line;

            for (auto argument : args)
            {
                if (!line.empty()) line += "  ";
                line += tostring(argument.get<sol::object>()).get<std::string>();
            }

            std::cout << "[lua] " << line << "\n";
        };

        lua.set_function("print", log);
        lua.set_function("Log", log);

        lua.create_named_table("Time");

        BindGameplay();
        BindVector();
        BindObject();
        BindCamera();
        BindScene();
        BindInput();
        BindAudio();
        BindUI();
        BindTween();
    }

    // =====================================================================
    // ScriptSystem
    // =====================================================================

    ScriptSystem::ScriptSystem() = default;

    ScriptSystem::~ScriptSystem()
    {
        Shutdown();
    }

    bool ScriptSystem::Initialize(Scene& scene, const ScriptServices& services)
    {
        Shutdown();

        impl = std::make_unique<Impl>();
        impl->scene = &scene;
        impl->services = services;

        try
        {
            impl->Bind();
        }
        catch (const std::exception& error)
        {
            std::cerr << "Erro ao iniciar a Lua: " << error.what() << "\n";
            impl.reset();
            return false;
        }

        impl->initialized = true;
        // (o sol.hpp 3.3.0 ainda traz SOL_VERSION_STRING "3.2.3"; a versao e a do cabecalho do arquivo)
        std::cout << "Scripts: " << LUA_RELEASE << " + sol2 v3.3.0\n";
        return true;
    }

    void ScriptSystem::Shutdown()
    {
        if (!impl)
        {
            return;
        }

        Stop();
        impl->classes.clear();
        impl.reset();
    }

    bool ScriptSystem::IsInitialized() const
    {
        return impl && impl->initialized;
    }

    void ScriptSystem::Start()
    {
        if (!impl)
        {
            return;
        }

        Stop();

        impl->running = true;
        impl->time = 0.0f;
        impl->frame = 0;
        impl->timeScale = 1.0f;
        impl->failed.clear();
        impl->failedMechanics.clear();

        sol::table time = impl->lua["Time"];
        time["dt"] = 0.0;
        time["time"] = 0.0;
        time["frame"] = 0;

        impl->RebuildLive();
        impl->CreateMissingInstances();

        Impl* self = impl.get();
        impl->damageListener = impl->scene->AddDamageListener([self](const DamageInfo& info) { self->OnDamageEvent(info); });

        // Start de todos antes do primeiro Update (um pode procurar o outro).
        for (size_t i = 0; i < impl->instances.size(); ++i)
        {
            Impl::Instance& instance = *impl->instances[i];
            GameObject* object = impl->Find(instance.id);

            if (!instance.dead && object && object->IsActiveInHierarchy())
            {
                instance.started = true;
                impl->Call(instance, "Start");
            }
        }

        impl->SweepDead();
    }

    void ScriptSystem::Stop()
    {
        if (!impl)
        {
            return;
        }

        if (impl->damageListener != 0)
        {
            impl->scene->RemoveDamageListener(impl->damageListener);
            impl->damageListener = 0;
        }

        // Sons em loop dos scripts param junto com o jogo.
        if (impl->services.audio) for (const int id : impl->audioLoops) impl->services.audio->StopLoop(id);
        impl->audioLoops.clear();

        // Telas de UI: relidas no proximo Play (podem ter sido editadas).
        impl->screens.clear();
        impl->uiTexts.clear();
        impl->uiClicked.clear();
        impl->uiClickedNow.clear();

        // A cena pode ja ter sido limpa: so mexe em objetos que existem.
        impl->RebuildLive();

        for (auto& instance : impl->instances)
        {
            if (GameObject* object = impl->Find(instance->id))
            {
                object->SetScriptCollisionCallbacks(nullptr, nullptr);
            }
        }

        impl->instances.clear();
        impl->byObject.clear();
        impl->failed.clear();
        impl->failedMechanics.clear();
        impl->failedReactions.clear();
        impl->timelineStates.clear();
        impl->timelinesStarted = false;
        impl->tweens.Clear();
        impl->uiMotion.clear();
        impl->reactionSources.clear();
        impl->messageText.clear();
        impl->messageTime = 0.0f;
        impl->warnedTargets.clear();
        impl->emitDepth = 0;
        impl->running = false;
        impl->lua.collect_garbage();
    }

    void ScriptSystem::Update(float deltaTime)
    {
        if (!impl || !impl->running)
        {
            return;
        }

        float unscaledDelta = deltaTime;

        {
        VERTEX_PROFILE("Scripts (Lua)");
        impl->reloadTimer += deltaTime;

        if (impl->reloadTimer >= 0.5f)
        {
            impl->reloadTimer = 0.0f;
            ReloadChangedScripts();
        }

        const float unscaled = deltaTime;
        unscaledDelta = unscaled;
        deltaTime *= impl->timeScale;

        impl->time += deltaTime;
        ++impl->frame;

        {
            float mx = 0.0f, my = 0.0f;
            impl->MousePosition(mx, my);
            impl->widgets.SetTargets(impl->services.ui, impl->services.font);
            impl->widgets.BeginFrame(impl->services.input, mx, my);
        }

        sol::table time = impl->lua["Time"];
        time["unscaledDt"] = unscaled;
        time["dt"] = deltaTime;
        time["time"] = impl->time;
        time["frame"] = impl->frame;

        impl->RebuildLive();
        impl->CreateMissingInstances();

        // Agentes que chegaram ao destino no ultimo quadro: OnArrive().
        for (size_t i = 0; i < impl->scene->GetGameObjectCount(); ++i)
        {
            GameObject* object = impl->scene->GetGameObject(i);

            if (object && object->HasNavAgent() && object->GetNavAgentState().arrived)
            {
                object->GetNavAgentState().arrived = false;
                impl->CallAll(object->GetId(), "OnArrive", [](sol::protected_function& f, sol::table& table) { return f(table); });
            }
        }

        // Por indice: Update pode criar objetos (novas instancias no fim).
        const size_t count = impl->instances.size();

        for (size_t i = 0; i < count && i < impl->instances.size(); ++i)
        {
            Impl::Instance& instance = *impl->instances[i];
            GameObject* object = impl->Find(instance.id);

            if (instance.dead || !object)
            {
                instance.dead = true;
                continue;
            }

            if (!object->IsActiveInHierarchy())
            {
                continue;
            }

            impl->SyncProperties(instance, *object);

            if (!instance.started)
            {
                instance.started = true;
                impl->Call(instance, "Start");

                if (!impl->Find(instance.id))
                {
                    continue;
                }
            }

            impl->CallWith(instance, "Update", [deltaTime](sol::protected_function& f, sol::table& self) { return f(self, deltaTime); });
        }

        impl->RebuildLive();
        impl->SweepDead();

        // Linhas do tempo depois dos scripts: na cutscene ela manda na camera.
        impl->UpdateTimelines(deltaTime);
        impl->tweens.Update(*impl->scene, deltaTime, unscaled);
        }   // fim da medida "Scripts (Lua)"

        // Telas de UI por cima do que os scripts desenharam. Os cliques ficam
        // visiveis para o Lua no proximo frame (UI.Clicked).
        impl->uiClicked = std::move(impl->uiClickedNow);
        impl->uiClickedNow.clear();
        VERTEX_PROFILE("Telas de UI");
        impl->DrawScreens();
        impl->DrawMessage(unscaledDelta);
    }

    float ScriptSystem::GetLuaMemoryKB() const
    {
        return impl && impl->initialized ? static_cast<float>(impl->lua.memory_used()) / 1024.0f : 0.0f;
    }

    int ScriptSystem::GetInstanceCount() const
    {
        return impl ? static_cast<int>(impl->instances.size()) : 0;
    }

    float ScriptSystem::GetTimeScale() const
    {
        return impl ? impl->timeScale : 1.0f;
    }

    void ScriptSystem::SetTimeScale(float scale)
    {
        if (impl) impl->timeScale = std::clamp(scale, 0.0f, 10.0f);
    }

    bool ScriptSystem::IsRunning() const
    {
        return impl && impl->running;
    }

    bool ScriptSystem::HasRunningScripts() const
    {
        return impl && impl->running && !impl->instances.empty();
    }

    int ScriptSystem::ReloadChangedScripts()
    {
        if (!impl)
        {
            return 0;
        }

        int reloaded = 0;

        for (auto& pair : impl->classes)
        {
            Impl::ScriptClass& cls = *pair.second;
            fs::file_time_type now{};
            const std::string resolved = FileSystem::ResolvePath(cls.path);

            if (!FileTime(resolved, now) || (cls.attempted && now == cls.time && resolved == cls.resolved))
            {
                continue;
            }

            const bool wasLoaded = cls.loaded;
            sol::table oldTable = cls.table;
            std::vector<ScriptProperty> oldProps = cls.props;

            if (!impl->LoadClass(cls))
            {
                impl->Report(cls.error + "  [o script continua com a versao anterior]");

                // Mantem a versao que funcionava.
                if (wasLoaded)
                {
                    cls.table = oldTable;
                    cls.props = oldProps;
                    cls.loaded = true;
                    cls.meta[sol::meta_function::index] = oldTable;
                }

                continue;
            }

            ++reloaded;
            std::cout << "Script recarregado: " << cls.path << "\n";

            // Instancias: mesmo estado, codigo novo; props novas ganham o padrao.
            for (auto& instance : impl->instances)
            {
                if (instance->cls != &cls)
                {
                    continue;
                }

                instance->broken.clear();

                for (const ScriptProperty& prop : cls.props)
                {
                    sol::object current = instance->self.raw_get<sol::object>(prop.name);

                    if (!current.valid() || current.get_type() == sol::type::lua_nil)
                    {
                        instance->self[prop.name] = impl->ToLua(prop.value);
                    }
                }

                impl->Call(*instance, "OnReload");
            }

            // Objetos que falharam antes tentam de novo no proximo Update.
            impl->failed.clear();
            impl->failedMechanics.clear();
        }

        return reloaded;
    }

    bool ScriptSystem::GetScriptProperties(const std::string& path, std::vector<ScriptProperty>& out, std::string& error)
    {
        out.clear();
        error.clear();

        if (!impl)
        {
            error = "scripts nao iniciados";
            return false;
        }

        auto& slot = impl->classes[path];

        if (!slot)
        {
            slot = std::make_unique<Impl::ScriptClass>();
            slot->path = path;
        }

        if (!slot->attempted)
        {
            impl->LoadClass(*slot);
        }

        if (!slot->loaded)
        {
            error = slot->error;
            return false;
        }

        out = slot->props;
        return true;
    }

    void ScriptSystem::ResetGameData()
    {
        impl->saveData = impl->lua.create_table();
        sol::object game = impl->lua["Game"];

        if (game.get_type() == sol::type::table)
        {
            game.as<sol::table>()["data"] = impl->lua.create_table();
        }
    }

    bool ScriptSystem::GetMechanicInfo(const std::string& path, MechanicInfo& out, std::string& error)
    {
        std::vector<ScriptProperty> ignored;

        if (!GetScriptProperties(path, ignored, error))
        {
            return false;
        }

        const Impl::ScriptClass& cls = *impl->classes[path];

        if (!cls.isMechanic)
        {
            error = path + ": nao tem a tabela 'mechanic'";
            return false;
        }

        out = cls.mechanic;
        return true;
    }

    int ScriptSystem::GetErrorCount() const
    {
        return impl ? impl->errorCount : 0;
    }

    bool ScriptSystem::RunString(const std::string& code, const std::string& chunkName, std::string& error)
    {
        if (!impl)
        {
            error = "scripts nao iniciados";
            return false;
        }

        sol::load_result chunk = impl->lua.load(code, "@" + chunkName);

        if (!chunk.valid())
        {
            sol::error e = chunk;
            error = Impl::Clean(e.what());
            return false;
        }

        sol::protected_function run(chunk.get<sol::protected_function>(), impl->traceback);
        sol::protected_function_result result = run();

        if (!result.valid())
        {
            sol::error e = result;
            error = Impl::Clean(e.what());
            return false;
        }

        return true;
    }

    bool ScriptSystem::WriteTemplate(const std::string& path, const std::string& className)
    {
        std::error_code fsError;
        fs::create_directories(Utf8Path(path).parent_path(), fsError);

        std::ofstream file(Utf8Path(path), std::ios::binary);

        if (!file)
        {
            return false;
        }

        const std::string& n = className;

        file << "-- " << n << ".lua: script da Vertex Engine.\n"
             << "-- Ligue a um objeto no Inspetor (secao Script). Manual: docs/ScriptsLua.md\n"
             << "-- Salve o arquivo e o editor recarrega sozinho, ate durante o Play.\n"
             << "\n"
             << "local " << n << " = {\n"
             << "    -- Variaveis editaveis no Inspetor (numero, true/false, texto ou Vec3).\n"
             << "    props = {\n"
             << "        velocidade = 2.0,\n"
             << "    },\n"
             << "}\n"
             << "\n"
             << "-- Uma vez, quando o jogo comeca (ou o objeto aparece).\n"
             << "function " << n << ":Start()\n"
             << "    -- self.object e o objeto deste script.\n"
             << "end\n"
             << "\n"
             << "-- Todo frame. dt = segundos desde o frame anterior.\n"
             << "function " << n << ":Update(dt)\n"
             << "    -- self.object:Rotate(Vec3(0, 90 * dt, 0))\n"
             << "end\n"
             << "\n"
             << "-- Quando outro objeto encosta (ou entra, se este for um gatilho).\n"
             << "function " << n << ":OnCollisionEnter(outro)\n"
             << "    -- Log(outro.name .. \" encostou em \" .. self.object.name)\n"
             << "end\n"
             << "\n"
             << "-- Quando o contato termina.\n"
             << "function " << n << ":OnCollisionExit(outro)\n"
             << "end\n"
             << "\n"
             << "return " << n << "\n";

        return static_cast<bool>(file);
    }
}
