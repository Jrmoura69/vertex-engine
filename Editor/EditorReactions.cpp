// Aba "Reacoes" do Inspetor: Quando <algo> -> Fazer <isto, depois isto...>.
//
// Cada reacao vira um caminho de script visual por baixo (Scripting/Reactions):
// o gatilho e um bloco de evento e cada passo um bloco de acao. A aba usa os
// mesmos campos do painel de blocos (DrawPinValueField) e sugere reacoes
// pelo tipo do objeto (Porta, Coletavel, Inimigo, luz, gatilho...).

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"
#include "Scripting/Reactions.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        const Vertex::NodeDef* Def(const std::string& type) { return Vertex::FindNodeDef(type); }

        std::string Title(const std::string& type)
        {
            const Vertex::NodeDef* def = Def(type);
            return def ? def->title : type;
        }

        VxIcon StepIcon(const std::string& type)
        {
            if (type == "action.sound") return VxIcon::Sound;
            if (type == "action.message" || type == "action.uiText" || type == "action.log") return VxIcon::Info;
            if (type == "action.setActive" || type == "action.toggleActive") return VxIcon::Power;
            if (type == "action.send") return VxIcon::Link;
            if (type == "action.particles") return VxIcon::Particles;
            if (type == "action.addData" || type == "action.setData") return VxIcon::Coin;
            if (type == "action.loadScene") return VxIcon::Scene;
            if (type == "action.spawn") return VxIcon::Prefab;
            if (type == "action.destroy") return VxIcon::Trash;
            if (type == "action.damage") return VxIcon::Damage;
            if (type == "action.animation" || type == "action.timeline") return VxIcon::Animation;
            if (type == "action.tweenMove") return VxIcon::Move;
            if (type == "action.tweenRotate") return VxIcon::Rotate;
            if (type == "action.tweenScale") return VxIcon::Scale;
            if (type == "flow.wait") return VxIcon::Step;
            return VxIcon::Play;
        }

        // Combo com uma lista de textos; devolve true se escolheu outro.
        bool Choose(const char* label, std::string& value, const std::vector<std::string>& options, const char* tooltip = nullptr)
        {
            if (options.empty()) return false;
            std::vector<const char*> names;
            int index = 0;
            for (size_t i = 0; i < options.size(); ++i)
            {
                names.push_back(options[i].c_str());
                if (options[i] == value) index = static_cast<int>(i);
            }
            if (!VertexProperty::Enum(label, index, names.data(), static_cast<int>(names.size()), tooltip).changed) return false;
            value = options[static_cast<size_t>(index)];
            return true;
        }
    }

    void EditorApp::DrawReactionsInspector(Vertex::GameObject& object)
    {
        std::vector<Vertex::Reaction>& reactions = object.GetReactions();
        const std::string title = reactions.empty() ? std::string("Reações") : "Reações (" + std::to_string(reactions.size()) + ")";

        if (!VertexInspector::BeginComponent((title + "##reacoes").c_str(), VxIcon::Link, reactions.empty() ? 0u : VxComponent_DefaultOpen))
        {
            return;
        }

        if (reactionOpenObject != object.GetId())
        {
            reactionOpenObject = object.GetId();
            reactionOpen = reactions.empty() ? -1 : 0;
            graphFields.clear();
        }

        const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
        if (now - mechanicLibraryTime > 4.0) RefreshMechanicLibrary();

        VertexInspector::Hint("Quando algo acontecer → faça isto. Sem programar; por baixo vira script visual.");

        // Nomes da cena (para os campos de objeto) e eventos/acoes conhecidos de cada objeto.
        std::vector<std::string> objectNames{ "" };
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* other = scene.GetGameObject(i);
            if (other && other != &object) objectNames.push_back(other->GetName());
        }

        auto infoOf = [this, &object](const std::string& name, bool events)
        {
            std::vector<std::string> list;
            const Vertex::GameObject* target = name.empty() ? &object : scene.FindGameObject(name.c_str());
            if (!target) return list;
            for (const Vertex::Mechanic& m : target->GetMechanics())
                for (const Vertex::MechanicInfo& info : mechanicLibrary)
                    if (info.name == m.type)
                        for (const std::string& item : events ? info.events : info.actions)
                            if (std::find(list.begin(), list.end(), item) == list.end()) list.push_back(item);
            // Linhas do tempo avisam "Terminou" e os eventos das trilhas de Evento.
            if (events)
                for (const Vertex::Timeline& timeline : target->GetTimelines())
                {
                    if (std::find(list.begin(), list.end(), "Terminou") == list.end()) list.push_back("Terminou");
                    for (const Vertex::TimelineTrack& track : timeline.tracks)
                        if (track.property == Vertex::TimelineProperty::Event)
                            for (const Vertex::TimelineKey& key : track.keys)
                                if (!key.text.empty() && std::find(list.begin(), list.end(), key.text) == list.end()) list.push_back(key.text);
                }
            return list;
        };

        // Campos de um bloco (gatilho ou passo). prefix: identifica os textos em edicao.
        auto fields = [&](const std::string& type, std::map<std::string, std::string>& values, const std::string& prefix) -> bool
        {
            const Vertex::NodeDef* def = Def(type);
            if (!def) return false;
            bool changed = false;

            for (const Vertex::PinDef& pin : def->inputs)
            {
                if (pin.kind == Vertex::PinKind::Flow) continue;
                VertexLayout::PushId(pin.id.c_str());
                const auto stored = values.find(pin.id);
                std::string value = stored != values.end() ? stored->second : pin.defaultValue;
                bool edited = false;

                const bool objectField = pin.kind == Vertex::PinKind::Object || (type == "event.world" && pin.id == "objeto") ||
                                         (type == "event.near" && pin.id == "quem");

                if (objectField)
                {
                    std::vector<std::string> shown = objectNames;
                    if (!value.empty() && std::find(shown.begin(), shown.end(), value) == shown.end()) shown.push_back(value);
                    std::vector<std::string> labels;
                    for (const std::string& n : shown) labels.push_back(n.empty() ? std::string("(este objeto)") : n);
                    int index = 0;
                    for (size_t i = 0; i < shown.size(); ++i) if (shown[i] == value) index = static_cast<int>(i);
                    std::vector<const char*> names;
                    for (const std::string& l : labels) names.push_back(l.c_str());
                    if (VertexProperty::Enum(pin.label.c_str(), index, names.data(), static_cast<int>(names.size()), "Objeto da cena").changed)
                    {
                        value = shown[static_cast<size_t>(index)];
                        edited = true;
                    }
                }
                else if (type == "event.world" && pin.id == "evento")
                {
                    const std::vector<std::string> events = infoOf(values.count("objeto") ? values["objeto"] : std::string(), true);
                    if (!events.empty())
                    {
                        if (std::find(events.begin(), events.end(), value) == events.end()) { value = events.front(); edited = true; }
                        edited |= Choose(pin.label.c_str(), value, events, "Eventos que as mecânicas desse objeto avisam");
                    }
                    else
                    {
                        edited = DrawPinValueField(pin, value, prefix + pin.id);
                        VertexInspector::Hint("Esse objeto não tem mecânicas: escreva o nome do evento.");
                    }
                }
                else if ((type == "action.timeline" || type == "action.timelineStop") && pin.id == "nome")
                {
                    std::vector<std::string> names;
                    const std::string targetName = values.count("objeto") ? values["objeto"] : std::string();
                    if (const Vertex::GameObject* target = targetName.empty() ? &object : scene.FindGameObject(targetName.c_str()))
                        for (const Vertex::Timeline& timeline : target->GetTimelines()) names.push_back(timeline.name);
                    if (!names.empty())
                    {
                        if (std::find(names.begin(), names.end(), value) == names.end()) { value = names.front(); edited = true; }
                        edited |= Choose(pin.label.c_str(), value, names, "Linhas do tempo do objeto");
                    }
                    else
                    {
                        edited = DrawPinValueField(pin, value, prefix + pin.id);
                        VertexInspector::Hint("Esse objeto não tem linha do tempo (painel Linha do Tempo).");
                    }
                }
                else if (type == "action.send" && pin.id == "acao")
                {
                    const std::vector<std::string> actions = infoOf(values.count("objeto") ? values["objeto"] : std::string(), false);
                    if (!actions.empty())
                    {
                        if (std::find(actions.begin(), actions.end(), value) == actions.end()) { value = actions.front(); edited = true; }
                        edited |= Choose(pin.label.c_str(), value, actions, "Ações das mecânicas do objeto");
                    }
                    else
                    {
                        edited = DrawPinValueField(pin, value, prefix + pin.id);
                    }
                }
                else
                {
                    edited = DrawPinValueField(pin, value, prefix + pin.id);
                }

                if (edited)
                {
                    values[pin.id] = value;
                    changed = true;
                }

                VertexLayout::PopId();
            }

            return changed;
        };

        int removeReaction = -1;
        int duplicateReaction = -1;

        for (size_t r = 0; r < reactions.size(); ++r)
        {
            Vertex::Reaction& reaction = reactions[r];
            VertexLayout::PushId(("reacao" + std::to_string(r)).c_str());
            const bool open = reactionOpen == static_cast<int>(r);
            const std::string summary = Vertex::Reactions::Describe(reaction) + (reaction.enabled ? "" : "  (desligada)");

            if (VertexLayout::Selectable(summary.c_str(), open ? VxIcon::ChevronRight : VxIcon::Play, open, Theme::Accent))
            {
                reactionOpen = open ? -1 : static_cast<int>(r);
                graphFields.clear();
            }

            if (VertexContextMenu::BeginItem("##menuReacao"))
            {
                if (VertexContextMenu::Item("Duplicar", VxIcon::Copy)) duplicateReaction = static_cast<int>(r);
                if (VertexContextMenu::Item(reaction.enabled ? "Desligar" : "Ligar", VxIcon::Power))
                {
                    RecordUndo("Ligar/desligar reação");
                    reaction.enabled = !reaction.enabled;
                }
                if (VertexContextMenu::Item("Apagar", VxIcon::Trash)) removeReaction = static_cast<int>(r);
                VertexContextMenu::End();
            }

            // Passos resumidos embaixo (mesmo fechada).
            if (!open)
            {
                for (const Vertex::ReactionStep& step : reaction.steps)
                {
                    VertexLayout::Text(("      → " + Vertex::Reactions::Describe(step)).c_str(), true);
                }
            }
            else
            {
                const std::string prefix = "r" + std::to_string(object.GetId()) + ":" + std::to_string(r) + ":";

                if (VertexProperty::Begin("##gatilho", 96.0f))
                {
                    // Gatilho
                    std::vector<std::string> triggerTitles;
                    int triggerIndex = 0;
                    const auto& triggers = Vertex::Reactions::Triggers();
                    for (size_t i = 0; i < triggers.size(); ++i)
                    {
                        triggerTitles.push_back(Title(triggers[i]));
                        if (triggers[i] == reaction.when) triggerIndex = static_cast<int>(i);
                    }
                    std::vector<const char*> names;
                    for (const std::string& t : triggerTitles) names.push_back(t.c_str());

                    if (VertexProperty::Enum("Quando", triggerIndex, names.data(), static_cast<int>(names.size())).changed)
                    {
                        RecordUndo("Gatilho da reação");
                        reaction.when = triggers[static_cast<size_t>(triggerIndex)];
                        reaction.values.clear();
                        graphFields.clear();
                    }

                    if (const Vertex::NodeDef* def = Def(reaction.when)) VertexInspector::Hint(def->help.c_str());
                    std::map<std::string, std::string> values = reaction.values;
                    if (fields(reaction.when, values, prefix + "q:"))
                    {
                        RecordUndo("Valor da reação");
                        reaction.values = values;
                    }

                    bool once = reaction.once;
                    if (VertexProperty::Bool("Só uma vez", once, "Depois da primeira vez, não faz mais").changed)
                    {
                        RecordUndo("Só uma vez");
                        reaction.once = once;
                    }

                    VertexProperty::End();
                }

                VertexLayout::Text("Fazer:", true);
                int removeStep = -1, upStep = -1;

                for (size_t s = 0; s < reaction.steps.size(); ++s)
                {
                    Vertex::ReactionStep& step = reaction.steps[s];
                    VertexLayout::PushId(("passo" + std::to_string(s)).c_str());
                    VertexLayout::Text((std::to_string(s + 1) + ". " + Title(step.type)).c_str());
                    VertexLayout::SameLine();
                    if (s > 0 && VertexButton("##subir", VxButtonStyle::Ghost, VxIcon::ArrowLeft)) upStep = static_cast<int>(s);
                    if (s > 0) VertexLayout::Tooltip("Fazer antes");
                    VertexLayout::SameLine();
                    if (VertexButton("##tirar", VxButtonStyle::Ghost, VxIcon::Trash)) removeStep = static_cast<int>(s);
                    VertexLayout::Tooltip("Tirar este passo");

                    if (VertexProperty::Begin("##camposPasso", 96.0f))
                    {
                        std::map<std::string, std::string> values = step.values;
                        if (fields(step.type, values, prefix + std::to_string(s) + ":"))
                        {
                            RecordUndo("Passo da reação");
                            step.values = values;
                        }
                        VertexProperty::End();
                    }

                    VertexLayout::PopId();
                }

                if (removeStep >= 0)
                {
                    RecordUndo("Tirar passo");
                    reaction.steps.erase(reaction.steps.begin() + removeStep);
                    graphFields.clear();
                }
                else if (upStep > 0)
                {
                    RecordUndo("Mover passo");
                    std::swap(reaction.steps[static_cast<size_t>(upStep)], reaction.steps[static_cast<size_t>(upStep - 1)]);
                    graphFields.clear();
                }

                if (VertexButton("Fazer…##passo", VxButtonStyle::Secondary, VxIcon::Plus)) VertexContextMenu::OpenPopup("##novoPasso");

                if (VertexContextMenu::BeginPopup("##novoPasso"))
                {
                    for (const std::string& type : Vertex::Reactions::Steps())
                    {
                        if (VertexContextMenu::Item(Title(type).c_str(), StepIcon(type)))
                        {
                            RecordUndo("Novo passo");
                            reaction.steps.push_back({ type, {} });
                            graphFields.clear();
                        }
                    }
                    VertexContextMenu::End();
                }

                VertexLayout::SameLine();
                if (VertexButton("Apagar##reacao", VxButtonStyle::Danger, VxIcon::Trash)) removeReaction = static_cast<int>(r);
                VertexLayout::Separator();
            }

            VertexLayout::PopId();
        }

        if (duplicateReaction >= 0)
        {
            RecordUndo("Duplicar reação");
            reactions.insert(reactions.begin() + duplicateReaction + 1, reactions[static_cast<size_t>(duplicateReaction)]);
            reactionOpen = duplicateReaction + 1;
            graphFields.clear();
        }

        if (removeReaction >= 0)
        {
            RecordUndo("Apagar reação");
            reactions.erase(reactions.begin() + removeReaction);
            reactionOpen = -1;
            graphFields.clear();
        }

        VertexLayout::Spacing(4.0f);

        if (VertexButton("Nova reação", VxButtonStyle::Primary, VxIcon::Plus))
        {
            RecordUndo("Nova reação");
            Vertex::Reaction reaction;
            reaction.when = "event.collision";
            reaction.steps.push_back({ "action.message", {} });
            reactions.push_back(reaction);
            reactionOpen = static_cast<int>(reactions.size()) - 1;
            graphFields.clear();
        }

        VertexLayout::SameLine();

        if (VertexButton("Sugestões", VxButtonStyle::Secondary, VxIcon::Star)) VertexContextMenu::OpenPopup("##sugestoes");
        VertexLayout::Tooltip("Reações prontas para este tipo de objeto");

        if (VertexContextMenu::BeginPopup("##sugestoes"))
        {
            for (const Vertex::Reactions::Suggestion& suggestion : Vertex::Reactions::Suggest(object, scene, mechanicLibrary))
            {
                if (VertexContextMenu::Item(suggestion.label.c_str(), VxIcon::Star))
                {
                    RecordUndo("Reação sugerida");
                    reactions.push_back(suggestion.reaction);
                    reactionOpen = static_cast<int>(reactions.size()) - 1;
                    graphFields.clear();
                }
            }
            VertexContextMenu::End();
        }

        if (!reactions.empty())
        {
            VertexLayout::SameLine();
            if (VertexButton("Abrir em blocos", VxButtonStyle::Ghost, VxIcon::Script)) OpenReactionsAsBlocks(object);
            VertexLayout::Tooltip("Vira um script visual (.vgraph) para editar em blocos");
        }

        VertexInspector::EndComponent();
    }

    bool EditorApp::OpenReactionsAsBlocks(Vertex::GameObject& object)
    {
        if (!project.IsOpen() || object.GetReactions().empty())
        {
            return false;
        }

        std::string base;
        for (const char c : std::string(object.GetName()))
        {
            const unsigned char u = static_cast<unsigned char>(c);
            base += (std::isalnum(u) || u >= 0x80) ? c : '_';
        }
        if (base.empty()) base = "Objeto";

        std::string relative = "Assets/Scripts/" + base + "_Reacoes.vgraph";
        std::error_code error;
        for (int n = 2; fs::exists(ToPath(project.ToAbsolute(relative)), error); ++n)
            relative = "Assets/Scripts/" + base + "_Reacoes" + std::to_string(n) + ".vgraph";

        fs::create_directories(ToPath(project.ToAbsolute("Assets/Scripts")), error);
        std::ofstream file(ToPath(project.ToAbsolute(relative)), std::ios::binary);
        file << Vertex::Reactions::ToGraph(object.GetReactions()).SaveToString();
        file.close();

        if (!file)
        {
            Notify("Não foi possível criar " + relative, VxNotifyKind::Error);
            return false;
        }

        // Sem script: o .vgraph assume e as reacoes saem (nao rodam duas vezes).
        if (object.GetScript().empty())
        {
            RecordUndo("Reações em blocos");
            object.SetScript(relative);
            object.GetReactions().clear();
            Notify("Reações viraram o script visual " + relative, VxNotifyKind::Success);
        }
        else
        {
            Notify("Blocos salvos em " + relative + " (o objeto já tem script: as reações continuam valendo)", VxNotifyKind::Info);
        }

        RefreshAssets();
        OpenGraphEditor(relative);
        return true;
    }
}
