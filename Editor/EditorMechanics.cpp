// Vertex Editor - Gameplay Composer: mecanicas prontas no Inspetor.
//
// Cada mecanica (Porta, Coletavel, Inventario...) aparece como um
// componente com os parametros do script, o botao para ligar/desligar,
// as conexoes ("Quando <evento> -> <acao> em <objeto>") e os botoes para
// abrir ou personalizar o codigo Lua. A biblioteca vem de
// Assets/Mechanics (engine) e das pastas de mecanicas do projeto.
//
// A interface usa so os componentes de Framework/VertexUI.h.

#include "EditorApp.h"
#include "EditorTheme.h"

#include "EditorPaths.h"

#include "Core/FileSystem.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        constexpr const char* CustomFolder = "Assets/Scripts/Mecanicas";

        VxIcon IconFor(const std::string& name)
        {
            if (name == "door") return VxIcon::Door;
            if (name == "hand") return VxIcon::Hand;
            if (name == "coin") return VxIcon::Coin;
            if (name == "move") return VxIcon::Move;
            if (name == "bag") return VxIcon::Bag;
            if (name == "zone") return VxIcon::Zone;
            if (name == "power") return VxIcon::Power;
            if (name == "heart") return VxIcon::Heart;
            if (name == "enemy") return VxIcon::Enemy;
            if (name == "damage") return VxIcon::Damage;
            if (name == "player") return VxIcon::Player;
            if (name == "camera") return VxIcon::Camera;
            if (name == "car") return VxIcon::Car;
            return VxIcon::Mechanic;
        }

        std::string FileName(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        bool IsSoundFile(const std::string& path)
        {
            std::string ext = FromPath(ToPath(path).extension());
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac";
        }

        // Pasta Assets/Mechanics da engine (ao lado do editor, ou acima dele).
        fs::path EngineMechanicsFolder()
        {
            const char* base = Vertex::FileSystem::BasePath();
            std::string prefix = base ? base : "";
            std::error_code error;

            for (int level = 0; level <= 3; ++level)
            {
                const fs::path candidate = ToPath(prefix + "Assets/Mechanics");

                if (fs::is_directory(candidate, error))
                {
                    return candidate;
                }

                prefix += "../";
            }

            return fs::path();
        }

        std::string ValueText(const Vertex::MechanicValue& value)
        {
            if (const std::string* text = std::get_if<std::string>(&value)) return *text;
            return std::string();
        }

        std::vector<const char*> Pointers(const std::vector<std::string>& texts)
        {
            std::vector<const char*> out;
            out.reserve(texts.size());
            for (const std::string& text : texts) out.push_back(text.c_str());
            return out;
        }
    }

    // =====================================================================
    // Biblioteca
    // =====================================================================

    void EditorApp::RefreshMechanicLibrary()
    {
        mechanicLibrary.clear();
        std::set<std::string> seen;
        std::error_code error;

        auto scan = [&](const fs::path& folder, const std::function<std::string(const fs::path&)>& relative)
        {
            if (folder.empty() || !fs::is_directory(folder, error))
            {
                return;
            }

            std::vector<fs::path> files;

            for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
            {
                if (it->is_regular_file(error) && it->path().extension() == ".lua") files.push_back(it->path());
            }

            std::sort(files.begin(), files.end());

            for (const fs::path& file : files)
            {
                const std::string script = relative(file);
                Vertex::MechanicInfo info;
                std::string message;

                if (scripts.GetMechanicInfo(script, info, message) && seen.insert(info.name + "|" + script).second)
                {
                    mechanicLibrary.push_back(info);
                }
            }
        };

        // Engine: caminho "Assets/Mechanics/X.lua" (achado ao lado do editor e do jogo exportado).
        scan(EngineMechanicsFolder(), [](const fs::path& file) { return "Assets/Mechanics/" + FromPath(file.filename()); });

        // Projeto: as mecanicas proprias e as personalizadas.
        if (project.IsOpen())
        {
            for (const char* folder : { "Assets/Mechanics", CustomFolder })
            {
                const fs::path absolute = ToPath(project.ToAbsolute(folder));

                if (EngineMechanicsFolder() == absolute) continue;
                scan(absolute, [this](const fs::path& file) { return project.ToRelative(FromPath(file)); });
            }
        }

        std::stable_sort(mechanicLibrary.begin(), mechanicLibrary.end(),
                         [](const Vertex::MechanicInfo& a, const Vertex::MechanicInfo& b) { return a.category < b.category; });
        mechanicLibraryTime = static_cast<double>(SDL_GetTicks()) / 1000.0;
    }

    bool EditorApp::AddMechanic(Vertex::GameObject& object, const Vertex::MechanicInfo& info)
    {
        if (object.FindMechanic(info.name))
        {
            Notify(std::string(object.GetName()) + " já tem a mecânica " + info.name, VxNotifyKind::Warning);
            return false;
        }

        RecordUndo("Mecânica " + info.name);
        object.GetMechanics().push_back(Vertex::Mechanic::Make(info.name, info.script));
        MarkDirty();
        Notify("Mecânica " + info.name + " adicionada em " + object.GetName(), VxNotifyKind::Success);
        return true;
    }

    bool EditorApp::CustomizeMechanic(Vertex::GameObject& object, size_t index)
    {
        if (index >= object.GetMechanics().size())
        {
            return false;
        }

        Vertex::Mechanic& mechanic = object.GetMechanics()[index];
        const std::string source = Vertex::FileSystem::ResolvePath(mechanic.script);
        std::string text;

        if (!Vertex::FileSystem::ReadTextFile(source, text))
        {
            Notify("Não foi possível ler " + mechanic.script, VxNotifyKind::Error);
            return false;
        }

        const std::string relative = std::string(CustomFolder) + "/" + FileName(mechanic.script);
        const fs::path destination = ToPath(project.ToAbsolute(relative));
        std::error_code error;
        fs::create_directories(destination.parent_path(), error);

        // Ja personalizada antes: so passa a usar (nao apaga o que foi mudado).
        if (!fs::exists(destination, error))
        {
            std::ofstream out(destination, std::ios::binary);
            out << text;

            if (!out)
            {
                Notify("Não foi possível criar " + relative, VxNotifyKind::Error);
                return false;
            }
        }

        RecordUndo("Personalizar " + mechanic.type);
        mechanic.script = relative;
        MarkDirty();
        RefreshAssets();
        mechanicLibraryTime = -100.0;
        Notify("Código de " + mechanic.type + " copiado para " + relative + " (só este projeto)", VxNotifyKind::Success);
        return true;
    }

    // =====================================================================
    // Inspetor
    // =====================================================================

    void EditorApp::DrawMechanicsInspector(Vertex::GameObject& object)
    {
        const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;

        if (now - mechanicLibraryTime > 4.0)
        {
            RefreshMechanicLibrary();
        }

        // Nomes dos objetos (alvos das conexoes) e itens conhecidos da cena.
        std::vector<std::string> objectNames{ "(este objeto)" };
        std::set<std::string> items;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* other = scene.GetGameObject(i);
            if (!other) continue;
            if (other != &object) objectNames.push_back(other->GetName());

            for (const Vertex::Mechanic& m : other->GetMechanics())
            {
                for (const char* key : { "item", "chave" })
                {
                    const auto found = m.params.find(key);
                    if (found != m.params.end() && !ValueText(found->second).empty()) items.insert(ValueText(found->second));
                }
            }
        }

        int removeIndex = -1;
        int moveUp = -1;
        auto& mechanics = object.GetMechanics();

        for (size_t index = 0; index < mechanics.size(); ++index)
        {
            Vertex::Mechanic& mechanic = mechanics[index];
            Vertex::MechanicInfo info;
            std::string error;
            const bool known = scripts.GetMechanicInfo(mechanic.script, info, error);
            const std::string title = (known ? info.name : mechanic.type) + (mechanic.enabled ? "" : "  (desligada)") + "##mec" + std::to_string(index);

            VertexLayout::PushId(("mecanica" + std::to_string(index)).c_str());
            VxComponentAction action = VxComponentAction::None;

            if (VertexInspector::BeginComponent(title.c_str(), known ? IconFor(info.icon) : VxIcon::Warning,
                                                VxComponent_DefaultOpen | VxComponent_Removable | VxComponent_Resettable, &action))
            {
                if (!known)
                {
                    VertexLayout::TextColored(("Script da mecânica com problema: " + error).c_str(), Theme::ErrorColor);
                }
                else
                {
                    if (!info.description.empty()) VertexInspector::Hint(info.description.c_str());

                    if (VertexProperty::Begin("##parametros"))
                    {
                        VertexProperty::Bool("Ligada", mechanic.enabled, "Desligada: fica no objeto, mas não roda no jogo");

                        for (const Vertex::MechanicParamInfo& param : info.params)
                        {
                            Vertex::MechanicValue value = param.value;
                            const auto stored = mechanic.params.find(param.name);
                            if (stored != mechanic.params.end() && stored->second.index() == param.value.index()) value = stored->second;

                            const char* label = param.label.c_str();
                            const char* tip = param.tooltip.empty() ? nullptr : param.tooltip.c_str();
                            bool changed = false;

                            if (bool* flag = std::get_if<bool>(&value))
                            {
                                changed = VertexProperty::Bool(label, *flag, tip).changed;
                            }
                            else if (float* number = std::get_if<float>(&value))
                            {
                                if (param.min < param.max && param.max - param.min <= 200.0f)
                                    changed = VertexProperty::Slider(label, *number, param.min, param.max, "%.2f", tip).changed;
                                else
                                    changed = VertexProperty::Float(label, *number, 0.1f, param.min, param.max, "%.2f", tip).changed;
                            }
                            else if (Vertex::Vector3* vector = std::get_if<Vertex::Vector3>(&value))
                            {
                                changed = VertexProperty::Vec3(label, &vector->x, 0.05f, "%.2f", nullptr, tip).changed;
                            }
                            else if (std::string* text = std::get_if<std::string>(&value))
                            {
                                if (!param.options.empty())
                                {
                                    const std::vector<const char*> names = Pointers(param.options);
                                    const auto at = std::find(param.options.begin(), param.options.end(), *text);
                                    int chosen = at == param.options.end() ? 0 : static_cast<int>(at - param.options.begin());

                                    if (VertexProperty::Enum(label, chosen, names.data(), static_cast<int>(names.size()), tip).changed)
                                    {
                                        *text = param.options[static_cast<size_t>(chosen)];
                                        changed = true;
                                    }
                                }
                                else if (param.hint == "objeto")
                                {
                                    std::vector<std::string> choices{ "(o jogador)" };
                                    for (size_t i = 1; i < objectNames.size(); ++i) choices.push_back(objectNames[i]);
                                    const auto at = std::find(choices.begin() + 1, choices.end(), *text);
                                    int chosen = text->empty() || at == choices.end() ? 0 : static_cast<int>(at - choices.begin());
                                    const std::vector<const char*> names = Pointers(choices);

                                    if (VertexProperty::Enum(label, chosen, names.data(), static_cast<int>(names.size()), tip).changed)
                                    {
                                        *text = chosen == 0 ? std::string() : choices[static_cast<size_t>(chosen)];
                                        changed = true;
                                    }
                                }
                                else if (param.hint == "som")
                                {
                                    changed = VertexProperty::Asset(label, *text, IsSoundFile, VxIcon::Sound, "(arraste um som)", tip).changed;
                                }
                                else
                                {
                                    char buffer[256];
                                    std::snprintf(buffer, sizeof(buffer), "%s", text->c_str());

                                    std::string itemTip = tip ? tip : "";
                                    if (param.hint == "item" && !items.empty())
                                    {
                                        itemTip += itemTip.empty() ? "Itens desta cena: " : "\nItens desta cena: ";
                                        bool first = true;
                                        for (const std::string& item : items) { itemTip += (first ? "" : ", ") + item; first = false; }
                                    }

                                    if (VertexProperty::Text(label, buffer, sizeof(buffer), itemTip.empty() ? nullptr : itemTip.c_str()).changed)
                                    {
                                        *text = buffer;
                                        changed = true;
                                    }
                                }
                            }

                            if (changed)
                            {
                                mechanic.params[param.name] = value;
                            }
                        }

                        VertexProperty::End();
                    }

                    // ---- Conexoes: quando <evento> -> <acao> em <objeto> ----
                    VertexLayout::Spacing(4.0f);
                    VertexLayout::Title(("Conexões (" + std::to_string(mechanic.connections.size()) + ")").c_str(), VxIcon::Link);

                    if (mechanic.connections.empty())
                    {
                        VertexInspector::Hint("Quando algo acontecer aqui, faça algo em outro objeto. Ex.: Abriu → Lâmpada: Ligar.");
                    }

                    int removeConnection = -1;

                    for (size_t c = 0; c < mechanic.connections.size(); ++c)
                    {
                        Vertex::MechanicConnection& connection = mechanic.connections[c];
                        VertexLayout::PushId(("conexao" + std::to_string(c)).c_str());

                        if (VertexProperty::Begin("##conexao"))
                        {
                            // Evento
                            std::vector<std::string> events = info.events;
                            if (std::find(events.begin(), events.end(), connection.event) == events.end()) events.push_back(connection.event);
                            int eventIndex = static_cast<int>(std::find(events.begin(), events.end(), connection.event) - events.begin());
                            const std::vector<const char*> eventNames = Pointers(events);

                            if (VertexProperty::Enum("Quando", eventIndex, eventNames.data(), static_cast<int>(eventNames.size())).changed)
                                connection.event = events[static_cast<size_t>(eventIndex)];

                            // Alvo
                            int targetIndex = 0;
                            if (!connection.target.empty())
                            {
                                const auto at = std::find(objectNames.begin() + 1, objectNames.end(), connection.target);
                                if (at != objectNames.end()) targetIndex = static_cast<int>(at - objectNames.begin());
                                else { objectNames.push_back(connection.target); targetIndex = static_cast<int>(objectNames.size()) - 1; }
                            }

                            const std::vector<const char*> targetNames = Pointers(objectNames);

                            if (VertexProperty::Enum("Alvo", targetIndex, targetNames.data(), static_cast<int>(targetNames.size())).changed)
                                connection.target = targetIndex == 0 ? std::string() : objectNames[static_cast<size_t>(targetIndex)];

                            // Acao: as das mecanicas do alvo
                            const Vertex::GameObject* target = connection.target.empty() ? &object : scene.FindGameObject(connection.target.c_str());
                            std::vector<std::string> labels;
                            std::vector<std::pair<std::string, std::string>> choices;   // mecanica, acao

                            if (target)
                            {
                                for (const Vertex::Mechanic& other : target->GetMechanics())
                                {
                                    Vertex::MechanicInfo otherInfo;
                                    std::string ignored;
                                    if (!scripts.GetMechanicInfo(other.script, otherInfo, ignored)) continue;

                                    for (const std::string& name : otherInfo.actions)
                                    {
                                        labels.push_back(otherInfo.name + " → " + name);
                                        choices.emplace_back(other.type, name);
                                    }
                                }
                            }

                            int actionIndex = -1;
                            for (size_t i = 0; i < choices.size(); ++i)
                                if (choices[i].first == connection.mechanic && choices[i].second == connection.action) actionIndex = static_cast<int>(i);

                            if (actionIndex < 0 && !connection.action.empty())
                            {
                                labels.push_back((connection.mechanic.empty() ? std::string("(todas)") : connection.mechanic) + " → " + connection.action);
                                choices.emplace_back(connection.mechanic, connection.action);
                                actionIndex = static_cast<int>(choices.size()) - 1;
                            }

                            if (choices.empty())
                            {
                                VertexProperty::ReadOnly("Faz", target ? "(o alvo não tem mecânicas com ações)" : "(objeto não existe)");
                            }
                            else
                            {
                                if (actionIndex < 0) actionIndex = 0;
                                const std::vector<const char*> actionNames = Pointers(labels);

                                if (VertexProperty::Enum("Faz", actionIndex, actionNames.data(), static_cast<int>(actionNames.size())).changed ||
                                    connection.action.empty())
                                {
                                    connection.mechanic = choices[static_cast<size_t>(actionIndex)].first;
                                    connection.action = choices[static_cast<size_t>(actionIndex)].second;
                                }
                            }

                            char argument[160];
                            std::snprintf(argument, sizeof(argument), "%s", connection.argument.c_str());

                            if (VertexProperty::Text("Valor", argument, sizeof(argument),
                                                     "Opcional (ex.: Moeda:3). Vazio = repassa quem causou o evento").changed)
                                connection.argument = argument;

                            VertexProperty::End();
                        }

                        if (VertexButton("Remover conexão", VxButtonStyle::Ghost, VxIcon::Trash)) removeConnection = static_cast<int>(c);
                        VertexLayout::Separator();
                        VertexLayout::PopId();
                    }

                    if (removeConnection >= 0)
                    {
                        RecordUndo("Remover conexão");
                        mechanic.connections.erase(mechanic.connections.begin() + removeConnection);
                        MarkDirty();
                    }

                    if (VertexButton("Conexão", VxButtonStyle::Secondary, VxIcon::Plus, !info.events.empty()))
                    {
                        RecordUndo("Nova conexão");
                        Vertex::MechanicConnection connection;
                        connection.event = info.events.front();
                        mechanic.connections.push_back(connection);
                        MarkDirty();
                    }

                    // ---- Codigo ----
                    VertexLayout::Spacing(4.0f);
                    const bool custom = mechanic.script.rfind(CustomFolder, 0) == 0 || mechanic.script.rfind("Assets/Mechanics/", 0) != 0;

                    if (VertexButton("Abrir código", VxButtonStyle::Ghost, VxIcon::Script))
                    {
                        const std::string path = FromPath(fs::absolute(ToPath(Vertex::FileSystem::ResolvePath(mechanic.script))).lexically_normal());
                        SDL_OpenURL(("file:///" + path).c_str());
                    }

                    VertexLayout::Tooltip(mechanic.script.c_str());
                    VertexLayout::SameLine();

                    if (!custom)
                    {
                        if (VertexButton("Personalizar", VxButtonStyle::Ghost, VxIcon::Pencil, project.IsOpen())) CustomizeMechanic(object, index);
                        VertexLayout::Tooltip("Copia o código para o projeto (Assets/Scripts/Mecanicas) e este objeto passa a usar a cópia");
                    }
                    else
                    {
                        const std::string library = "Assets/Mechanics/" + FileName(mechanic.script);
                        const bool hasLibrary = !EngineMechanicsFolder().empty() && fs::exists(EngineMechanicsFolder() / ToPath(FileName(mechanic.script)));

                        if (VertexButton("Usar a da biblioteca", VxButtonStyle::Ghost, VxIcon::ArrowLeft, hasLibrary))
                        {
                            RecordUndo("Mecânica da biblioteca");
                            mechanic.script = library;
                            MarkDirty();
                        }

                        VertexLayout::Tooltip("Volta ao código original da Vertex (a cópia do projeto não é apagada)");
                    }

                    if (index > 0)
                    {
                        VertexLayout::SameLine();
                        if (VertexIconButton("##subirMecanica", VxIcon::ArrowLeft, "Subir na lista")) moveUp = static_cast<int>(index);
                    }
                }

                VertexInspector::EndComponent();
            }

            if (action == VxComponentAction::Remove)
            {
                removeIndex = static_cast<int>(index);
            }
            else if (action == VxComponentAction::Reset)
            {
                RecordUndo("Restaurar " + mechanic.type);
                mechanic.params.clear();
                MarkDirty();
            }

            VertexLayout::PopId();
        }

        if (removeIndex >= 0)
        {
            RecordUndo("Remover mecânica " + mechanics[static_cast<size_t>(removeIndex)].type);
            mechanics.erase(mechanics.begin() + removeIndex);
            MarkDirty();
        }

        if (moveUp > 0)
        {
            RecordUndo("Ordem das mecânicas");
            std::swap(mechanics[static_cast<size_t>(moveUp)], mechanics[static_cast<size_t>(moveUp - 1)]);
            MarkDirty();
        }

        // ---- Adicionar ----
        VertexLayout::Spacing(4.0f);

        if (VertexButton("Adicionar mecânica", VxButtonStyle::Primary, VxIcon::Mechanic, !IsPlaying(), -1.0f))
        {
            VertexContextMenu::OpenPopup("##adicionarMecanica");
        }

        if (VertexContextMenu::BeginPopup("##adicionarMecanica"))
        {
            std::string category;

            for (const Vertex::MechanicInfo& info : mechanicLibrary)
            {
                if (info.category != category)
                {
                    if (!category.empty()) VertexContextMenu::Separator();
                    category = info.category;
                    VertexLayout::Text(category.c_str(), true);
                }

                const bool present = object.FindMechanic(info.name) != nullptr;
                const bool fromProject = info.script.rfind("Assets/Mechanics/", 0) != 0 || info.script.rfind(CustomFolder, 0) == 0;
                const std::string label = info.name + (fromProject ? "  (projeto)" : "") + "##" + info.script;

                if (VertexContextMenu::Item(label.c_str(), IconFor(info.icon), nullptr, !present, present))
                {
                    AddMechanic(object, info);
                }

                VertexLayout::Tooltip(info.description.c_str());
            }

            if (mechanicLibrary.empty())
            {
                VertexLayout::Text("Nenhuma mecânica encontrada (pasta Assets/Mechanics).", true);
            }

            VertexContextMenu::End();
        }
    }
}
