#include "Reactions.h"

#include "../Scenes/GameObject.h"
#include "../Scenes/Mechanic.h"
#include "../Scenes/Scene.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>

namespace Vertex
{
    namespace
    {
        std::string Value(const std::map<std::string, std::string>& values, const std::string& type, const std::string& pin)
        {
            const auto found = values.find(pin);
            if (found != values.end()) return found->second;
            const NodeDef* def = FindNodeDef(type);
            const PinDef* input = def ? def->Input(pin) : nullptr;
            return input ? input->defaultValue : std::string();
        }

        std::string ObjectText(const std::string& name)
        {
            return name.empty() ? std::string("este objeto") : name;
        }

        std::string FileName(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        Reaction Make(const std::string& when, std::map<std::string, std::string> values, std::vector<ReactionStep> steps, bool once = false)
        {
            Reaction r;
            r.when = when;
            r.values = std::move(values);
            r.steps = std::move(steps);
            r.once = once;
            return r;
        }

        bool HasMechanic(const GameObject& object, const std::string& type)
        {
            for (const Mechanic& m : object.GetMechanics()) if (m.type == type) return true;
            return false;
        }

        // Objeto da cena mais perto deste que satisfaz 'test'.
        template <typename Test>
        std::string Nearest(const GameObject& self, const Scene& scene, Test test)
        {
            const Vector3 origin = self.GetWorldPosition();
            float best = 1e30f;
            std::string name;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const GameObject* other = scene.GetGameObject(i);
                if (!other || other == &self || !test(*other)) continue;
                const float d = (other->GetWorldPosition() - origin).LengthSquared();
                if (d < best) { best = d; name = other->GetName(); }
            }

            return name;
        }
    }

    namespace Reactions
    {
        const std::vector<std::string>& Triggers()
        {
            static const std::vector<std::string> list = { "event.world", "event.collision", "event.collisionExit", "event.near", "event.key",
                                                           "event.start", "event.timer", "event.damage", "event.death", "event.ui" };
            return list;
        }

        const std::vector<std::string>& Steps()
        {
            static const std::vector<std::string> list = {
                "action.sound", "action.message", "action.tweenMove", "action.tweenRotate", "action.tweenScale", "action.timeline", "action.setActive", "action.toggleActive", "action.send", "action.particles",
                "action.addData", "action.setData", "action.uiText", "action.uiShow", "action.uiHide", "action.spawn", "action.destroy",
                "action.damage", "action.impulse", "action.animation", "action.setPosition", "action.loadScene", "action.log", "flow.wait",
            };
            return list;
        }

        std::string Describe(const Reaction& reaction)
        {
            const auto v = [&](const char* pin) { return Value(reaction.values, reaction.when, pin); };
            const std::string& t = reaction.when;
            std::string text;

            if (t == "event.world") text = "Quando " + ObjectText(v("objeto")) + ": " + v("evento");
            else if (t == "event.collision") text = "Ao tocar em algo";
            else if (t == "event.collisionExit") text = "Ao deixar de tocar";
            else if (t == "event.near") text = "Quando " + v("quem") + " chegar a " + v("distancia") + " m";
            else if (t == "event.key") text = "Ao apertar " + v("tecla");
            else if (t == "event.start") text = "Ao começar";
            else if (t == "event.timer") text = "A cada " + v("segundos") + " s";
            else if (t == "event.damage") text = "Ao levar dano";
            else if (t == "event.death") text = "Ao morrer";
            else if (t == "event.ui") text = "Ao clicar em " + v("nome");
            else
            {
                const NodeDef* def = FindNodeDef(t);
                text = def ? def->title : t;
            }

            if (reaction.once) text += " (só uma vez)";
            return text;
        }

        std::string Describe(const ReactionStep& step)
        {
            const auto v = [&](const char* pin) { return Value(step.values, step.type, pin); };
            const std::string& t = step.type;

            if (t == "action.sound") return "Tocar som " + (v("som").empty() ? std::string("(escolha)") : FileName(v("som")));
            if (t == "action.message") return "Mostrar \"" + v("texto") + "\"";
            if (t == "action.setActive") return (v("ligado") == "false" ? "Desligar " : "Ligar ") + ObjectText(v("objeto"));
            if (t == "action.toggleActive") return "Alternar " + ObjectText(v("objeto"));
            if (t == "action.send") return "Mandar \"" + v("acao") + "\" para " + ObjectText(v("objeto"));
            if (t == "action.particles") return "Soltar partículas de " + ObjectText(v("objeto"));
            if (t == "action.addData") return "Somar " + v("quantidade") + " em " + v("chave");
            if (t == "action.setData") return "Guardar " + v("chave") + " = " + v("valor");
            if (t == "action.destroy") return "Destruir " + ObjectText(v("objeto"));
            if (t == "action.loadScene") return "Ir para a cena " + FileName(v("cena"));
            if (t == "action.timeline") return "Tocar " + (v("nome").empty() ? std::string("a linha do tempo") : "\"" + v("nome") + "\"") + " de " + ObjectText(v("objeto"));
            if (t == "flow.wait") return "Esperar " + v("segundos") + " s";
            if (t == "action.tweenMove") return (v("relativo") == "false" ? "Mover suave " : "Mover suave +") + v("destino") + " (" + v("segundos") + " s) " + ObjectText(v("objeto"));
            if (t == "action.tweenRotate") return "Girar " + v("graus") + "° (" + v("segundos") + " s) " + ObjectText(v("objeto"));
            if (t == "action.tweenScale") return "Escalar para " + v("escala") + " " + ObjectText(v("objeto"));
            const NodeDef* def = FindNodeDef(t);
            return def ? def->title : t;
        }

        VisualGraph ToGraph(const std::vector<Reaction>& reactions)
        {
            VisualGraph graph;
            int next = 1;
            float y = 40.0f;

            for (const Reaction& reaction : reactions)
            {
                if (!reaction.enabled) continue;

                GraphNode event;
                event.id = next++;
                event.type = reaction.when;
                event.x = 40.0f;
                event.y = y;
                event.values = reaction.values;
                event.comment = Describe(reaction);
                graph.nodes.push_back(event);

                int previous = event.id;
                std::string previousPin = "then";
                float x = 440.0f;

                if (reaction.once)
                {
                    GraphNode once;
                    once.id = next++;
                    once.type = "flow.once";
                    once.x = x;
                    once.y = y;
                    graph.nodes.push_back(once);
                    graph.links.push_back({ previous, previousPin, once.id, "in" });
                    previous = once.id;
                    x += 340.0f;
                }

                for (const ReactionStep& step : reaction.steps)
                {
                    GraphNode node;
                    node.id = next++;
                    node.type = step.type;
                    node.x = x;
                    node.y = y;
                    node.values = step.values;
                    graph.nodes.push_back(node);
                    graph.links.push_back({ previous, previousPin, node.id, "in" });
                    previous = node.id;
                    previousPin = "then";
                    x += 340.0f;
                }

                y += 170.0f;
            }

            return graph;
        }

        bool Compile(const std::vector<Reaction>& reactions, std::string& lua, std::string& error)
        {
            for (const Reaction& reaction : reactions)
            {
                const NodeDef* def = FindNodeDef(reaction.when);
                if (!def || !def->event)
                {
                    error = "gatilho desconhecido \"" + reaction.when + "\"";
                    return false;
                }

                for (const ReactionStep& step : reaction.steps)
                {
                    const NodeDef* stepDef = FindNodeDef(step.type);
                    if (!stepDef || stepDef->event || stepDef->inputs.empty() || stepDef->inputs[0].kind != PinKind::Flow)
                    {
                        error = "passo desconhecido \"" + step.type + "\" em \"" + Describe(reaction) + "\"";
                        return false;
                    }
                }
            }

            const CompileResult result = CompileToLua(ToGraph(reactions), "Reacoes");

            if (!result.ok)
            {
                error = result.errors.empty() ? std::string("reações com erro") : result.errors.front();
                return false;
            }

            lua = result.lua;
            return true;
        }

        std::string Key(const std::vector<Reaction>& reactions)
        {
            // FNV-1a do conteudo.
            std::uint64_t hash = 1469598103934665603ull;
            auto mix = [&hash](const std::string& text)
            {
                for (const unsigned char c : text) { hash ^= c; hash *= 1099511628211ull; }
                hash ^= 0xFF;
                hash *= 1099511628211ull;
            };

            for (const Reaction& r : reactions)
            {
                mix(r.when);
                mix(r.once ? "1" : "0");
                mix(r.enabled ? "1" : "0");
                for (const auto& [k, value] : r.values) { mix(k); mix(value); }
                for (const ReactionStep& step : r.steps)
                {
                    mix(step.type);
                    for (const auto& [k, value] : step.values) { mix(k); mix(value); }
                }
            }

            return std::to_string(hash);
        }

        std::string FindPlayerName(const Scene& scene)
        {
            std::string byName;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const GameObject* o = scene.GetGameObject(i);
                if (!o) continue;
                if (HasMechanic(*o, "Controle de Personagem")) return o->GetName();
                std::string lower = o->GetName();
                std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (byName.empty() && (lower == "jogador" || lower == "player")) byName = o->GetName();
            }

            if (!byName.empty()) return byName;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const GameObject* o = scene.GetGameObject(i);
                if (o && HasMechanic(*o, "Controle de Veículo")) return o->GetName();
            }

            return std::string();
        }

        std::vector<Suggestion> Suggest(const GameObject& object, const Scene& scene, const std::vector<MechanicInfo>& library)
        {
            std::vector<Suggestion> list;
            const std::string player = FindPlayerName(scene);
            const std::string who = player.empty() ? std::string("Jogador") : player;
            auto add = [&list](const std::string& label, Reaction reaction) { list.push_back({ label, std::move(reaction) }); };
            auto world = [](const std::string& event) { return std::map<std::string, std::string>{ { "objeto", "" }, { "evento", event } }; };

            const std::string light = Nearest(object, scene, [](const GameObject& o) { return o.HasLight(); });
            const std::string door = Nearest(object, scene, [](const GameObject& o) { return HasMechanic(o, "Porta"); });

            // Eventos que as mecanicas deste objeto avisam.
            std::set<std::string> events;
            for (const Mechanic& m : object.GetMechanics())
                for (const MechanicInfo& info : library)
                    if (info.name == m.type) events.insert(info.events.begin(), info.events.end());

            if (HasMechanic(object, "Porta"))
            {
                add("Quando abrir: tocar um som", Make("event.world", world("Abriu"), { { "action.sound", { { "som", "" } } } }));
                if (!light.empty())
                    add("Quando abrir: acender \"" + light + "\"",
                        Make("event.world", world("Abriu"), { { "action.setActive", { { "objeto", light }, { "ligado", "true" } } } }));
                add("Trancada: avisar o jogador", Make("event.world", world("Tentou abrir trancada"), { { "action.message", { { "texto", "Está trancada. Ache a chave." } } } }));
                add("Quando abrir pela 1ª vez: mostrar aviso",
                    Make("event.world", world("Abriu"), { { "action.message", { { "texto", "Uma passagem se abriu!" } } } }, true));
            }

            if (HasMechanic(object, "Coletável"))
            {
                add("Quando coletado: +1 moeda e aviso",
                    Make("event.world", world("Coletado"), { { "action.addData", { { "chave", "moedas" }, { "quantidade", "1" } } },
                                                              { "action.message", { { "texto", "+1 moeda" }, { "segundos", "1.2" } } } }));
                add("Quando coletado: tocar um som", Make("event.world", world("Coletado"), { { "action.sound", { { "som", "" } } } }));
            }

            if (events.count("Morreu") || object.HasHealth())
            {
                const bool mechanicDeath = events.count("Morreu") > 0;
                Reaction r = Make(mechanicDeath ? "event.world" : "event.death", mechanicDeath ? world("Morreu") : std::map<std::string, std::string>{},
                                  { { "action.addData", { { "chave", "pontos" }, { "quantidade", "10" } } } });
                if (object.HasParticles()) r.steps.insert(r.steps.begin(), { "action.particles", { { "objeto", "" }, { "quantidade", "60" } } });
                add("Quando morrer: +10 pontos", r);
                add("Ao levar dano: tocar um som", Make("event.damage", {}, { { "action.sound", { { "som", "" } } } }));
            }

            if (events.count("Viu o alvo"))
            {
                add("Quando ver o jogador: avisar", Make("event.world", world("Viu o alvo"), { { "action.message", { { "texto", "Você foi visto!" }, { "segundos", "1.5" } } } }));
            }

            if (HasMechanic(object, "Área de gatilho") || (object.HasCollider() && object.GetCollider().isTrigger))
            {
                const bool area = HasMechanic(object, "Área de gatilho");
                const std::string when = area ? "event.world" : "event.collision";
                const auto values = area ? world("Entrou") : std::map<std::string, std::string>{};
                if (!door.empty())
                    add("Quando alguém entrar: abrir \"" + door + "\"",
                        Make(when, values, { { "action.send", { { "objeto", door }, { "acao", "Abrir" } } } }));
                add("Quando alguém entrar: mostrar aviso", Make(when, values, { { "action.message", { { "texto", "Checkpoint!" } } } }, true));
                add("Quando alguém entrar: ir para a próxima fase", Make(when, values, { { "action.loadScene", { { "cena", "" } } } }));
            }

            if (HasMechanic(object, "Interagível"))
            {
                add("Ao interagir: tocar um som", Make("event.world", world("Interagiu"), { { "action.sound", { { "som", "" } } } }));
                if (!light.empty())
                    add("Ao interagir: alternar \"" + light + "\"", Make("event.world", world("Interagiu"), { { "action.toggleActive", { { "objeto", light } } } }));
            }

            if (HasMechanic(object, "Ligar/Desligar") || object.HasLight())
            {
                add("Ao apertar F: alternar a luz", Make("event.key", { { "tecla", "F" } }, { { "action.toggleActive", { { "objeto", "" } } } }));
            }

            if (object.HasVehicle() || HasMechanic(object, "Controle de Veículo"))
            {
                add("Ao cair do mapa: avisar", Make("event.world", world("Caiu do mapa"), { { "action.message", { { "texto", "Voltando para a pista..." } } } }));
            }

            if (object.HasParticles())
            {
                add("Ao começar: soltar partículas", Make("event.start", {}, { { "action.particles", { { "objeto", "" }, { "quantidade", "40" } } } }));
            }

            // Movimento suave
            if (HasMechanic(object, "Coletável"))
            {
                add("Quando coletado: crescer e sumir", Make("event.world", world("Coletado"),
                    { { "action.tweenScale", { { "objeto", "" }, { "escala", "1.6,1.6,1.6" }, { "segundos", "0.25" }, { "curva", "voltar" } } } }));
            }
            add("Quando " + who + " chegar perto: subir 2 m suave",
                Make("event.near", { { "quem", who }, { "distancia", "3" } },
                     { { "action.tweenMove", { { "objeto", "" }, { "destino", "0,2,0" }, { "segundos", "1" }, { "curva", "saida" }, { "relativo", "true" } } } }, true));

            // Linhas do tempo do objeto.
            for (const Timeline& timeline : object.GetTimelines())
            {
                add("Quando " + who + " chegar perto: tocar \"" + timeline.name + "\"",
                    Make("event.near", { { "quem", who }, { "distancia", "3" } }, { { "action.timeline", { { "objeto", "" }, { "nome", timeline.name } } } }));
                add("Quando \"" + timeline.name + "\" terminar: mostrar aviso",
                    Make("event.world", world("Terminou"), { { "action.message", { { "texto", timeline.name + " terminou" } } } }));
                break;
            }

            // Para qualquer objeto.
            if (object.GetName() != who)
            {
                add("Quando " + who + " chegar perto: mostrar aviso",
                    Make("event.near", { { "quem", who }, { "distancia", "3" } }, { { "action.message", { { "texto", "Aperte E" } } } }));
            }
            add("Ao começar: tocar música ou som", Make("event.start", {}, { { "action.sound", { { "som", "" } } } }));
            add("A cada 5 s: soltar partículas", Make("event.timer", { { "segundos", "5" } }, { { "action.particles", { { "objeto", "" }, { "quantidade", "30" } } } }));

            return list;
        }
    }
}
