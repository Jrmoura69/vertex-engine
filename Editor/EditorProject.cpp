#include "EditorProject.h"
#include "Core/FileSystem.h"
#include "EditorPaths.h"

#include "Scenes/Scene.h"
#include "Scenes/SceneSerializer.h"

#include <json.hpp>

#include <iostream>

#include "../Engine/Core/FileVersion.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        using Json = nlohmann::ordered_json;

        std::string Generic(const fs::path& path)
        {
            return FromPath(path.lexically_normal());
        }

        std::string Absolute(const std::string& path)
        {
            std::error_code error;
            fs::path absolute = fs::absolute(ToPath(path), error);

            if (error)
            {
                return path;
            }

            std::string result = Generic(absolute);

            // Sem barra no fim ("C:/Jogos/MeuJogo/" -> "C:/Jogos/MeuJogo").
            while (result.size() > 1 && result.back() == '/' && !(result.size() == 3 && result[1] == ':'))
            {
                result.pop_back();
            }

            return result;
        }

        bool WriteStarterScene(const std::string& path, std::string& error)
        {
            Vertex::Scene scene;

            scene.SetBackgroundColor(Vertex::Vector3(0.42f, 0.55f, 0.72f));
            scene.SetAmbientColor(Vertex::Vector3(0.32f, 0.36f, 0.44f));
            scene.GetDirectionalLight().SetDirection(Vertex::Vector3(0.5f, -1.0f, -0.4f));
            scene.GetDirectionalLight().SetIntensity(2.4f);
            scene.SetShadowArea(Vertex::Vector3(0.0f, 0.0f, 0.0f), 16.0f);

            Vertex::Camera camera;
            camera.SetPosition(Vertex::Vector3(0.0f, 3.0f, 8.0f));
            camera.LookAt(Vertex::Vector3(0.0f, 0.5f, 0.0f));
            scene.SetCamera(camera);

            // Projetos novos: sombra do sol seguindo a camera (cenarios de qualquer tamanho).
            scene.GetShadows().cascades = true;

            Vertex::GameObject& floor = scene.CreateGameObject("Chao");
            floor.SetPrimitive(Vertex::MeshSource::Plane(20.0f, 10.0f));
            floor.GetMaterial().SetBaseColor(Vertex::Vector3(0.55f, 0.57f, 0.6f));
            floor.GetMaterial().SetRoughness(0.9f);
            floor.SetBoxCollider(Vertex::Vector3(10.0f, 0.05f, 10.0f), Vertex::Vector3(0.0f, -0.05f, 0.0f));

            Vertex::GameObject& cube = scene.CreateGameObject("Cubo");
            cube.SetPrimitive(Vertex::MeshSource::Cube());
            cube.GetTransform().SetPosition(Vertex::Vector3(0.0f, 0.5f, 0.0f));
            cube.GetMaterial().SetBaseColor(Vertex::Vector3(0.9f, 0.45f, 0.2f));
            cube.FitBoxColliderToMesh();
            cube.SetBodyType(Vertex::BodyType::Dynamic);

            if (!Vertex::SceneSerializer::SaveScene(scene, path))
            {
                error = "nao foi possivel gravar " + path;
                return false;
            }

            return true;
        }

        std::string FindFirstScene(const std::string& root)
        {
            std::vector<std::string> found;
            std::error_code error;

            for (fs::recursive_directory_iterator it(ToPath(root), fs::directory_options::skip_permission_denied, error), end;
                 !error && it != end; it.increment(error))
            {
                const std::string name = FromPath(it->path().filename());

                // Nao entra em pastas de build nem ocultas.
                if (it->is_directory(error) && (IsIgnoredFolder(name) || name == "External"))
                {
                    it.disable_recursion_pending();
                    continue;
                }

                if (it->path().extension() == ".vscene")
                {
                    found.push_back(Generic(fs::relative(it->path(), ToPath(root), error)));
                }
            }

            std::sort(found.begin(), found.end());
            return found.empty() ? std::string() : found.front();
        }
    }

    std::string EditorProject::FilePath() const
    {
        return root + "/" + FileName;
    }

    std::string EditorProject::ToAbsolute(const std::string& path) const
    {
        if (path.empty() || root.empty())
        {
            return path;
        }

        const fs::path p = ToPath(path);

        if (p.is_absolute())
        {
            return Generic(p);
        }

        return Generic(ToPath(root) / p);
    }

    std::string EditorProject::ToRelative(const std::string& path) const
    {
        if (path.empty() || root.empty())
        {
            return path;
        }

        const std::string absolute = Absolute(path);
        const std::string prefix = root + "/";

        if (absolute.size() > prefix.size() && absolute.compare(0, prefix.size(), prefix) == 0)
        {
            return absolute.substr(prefix.size());
        }

        return absolute;
    }

    bool EditorProject::Save(std::string& error) const
    {
        Json json;
        Vertex::FileVersion::Stamp(json, "vertex-project");
        json["name"] = name;
        json["startScene"] = startScene;

        // Configuracoes do jogo exportado (o mesmo conteudo do game.vgame).
        Json gameJson = Json::parse(game.ToJson(), nullptr, false);
        gameJson.erase("format");
        gameJson.erase("version");
        gameJson.erase("engine");
        gameJson.erase("startScene");
        gameJson.erase("packed");
        json["game"] = gameJson;

        // Projeto de outra versao: guarda o original antes de salvar por cima.
        Vertex::FileVersion::BackupBeforeOverwrite(FilePath(), Vertex::FileVersion::CurrentVersion("vertex-project"));

        std::ofstream file(ToPath(FilePath()), std::ios::binary);

        if (!file)
        {
            error = "nao foi possivel gravar " + FilePath();
            return false;
        }

        file << json.dump(2) << "\n";
        return static_cast<bool>(file);
    }

    bool EditorProject::IsValidName(const std::string& name)
    {
        if (name.empty() || name == "." || name == ".." || name.size() > 100)
        {
            return false;
        }

        return name.find_first_of("/\\:*?\"<>|") == std::string::npos &&
               name.front() != ' ' && name.back() != ' ' && name.back() != '.';
    }

    bool EditorProject::Create(const std::string& parentFolder, const std::string& projectName, EditorProject& out, std::string& error)
    {
        if (!IsValidName(projectName))
        {
            error = "nome invalido (nao use / \\ : * ? \" < > |)";
            return false;
        }

        if (parentFolder.empty())
        {
            error = "escolha a pasta onde criar o projeto";
            return false;
        }

        const fs::path folder = ToPath(Absolute(parentFolder)) / ToPath(projectName);
        std::error_code fsError;

        if (fs::exists(folder, fsError) && !fs::is_empty(folder, fsError))
        {
            error = "a pasta " + Generic(folder) + " ja existe e nao esta vazia";
            return false;
        }

        for (const char* sub : { "Assets/Models", "Assets/Textures", "Assets/Sounds", "Scenes", "Prefabs" })
        {
            fs::create_directories(folder / sub, fsError);

            if (fsError)
            {
                error = "nao foi possivel criar " + Generic(folder / sub) + ": " + fsError.message();
                return false;
            }
        }

        EditorProject project;
        project.root = Absolute(FromPath(folder));
        project.name = projectName;
        project.startScene = "Scenes/main.vscene";
        project.game.name = projectName;

        if (!WriteStarterScene(project.ToAbsolute(project.startScene), error) || !project.Save(error))
        {
            return false;
        }

        // Scripts de exemplo da engine (jogador, camera, inimigo, moeda,
        // porta, menu) para o projeto ja comecar com eles.
        if (const char* base = Vertex::FileSystem::BasePath())
        {
            const fs::path examples = ToPath(base) / "Assets" / "Scripts";

            if (fs::is_directory(examples, fsError))
            {
                fs::create_directories(folder / "Assets" / "Scripts", fsError);
                fs::copy(examples, folder / "Assets" / "Scripts", fs::copy_options::recursive | fs::copy_options::skip_existing, fsError);
            }
        }

        out = project;
        return true;
    }

    bool EditorProject::Open(const std::string& folder, EditorProject& out, std::string& error)
    {
        std::string path = Absolute(folder);
        std::error_code fsError;

        // Aceita tambem o caminho do proprio Projeto.vproject.
        if (fs::is_regular_file(ToPath(path), fsError) && ToPath(path).extension() == ".vproject")
        {
            path = Generic(ToPath(path).parent_path());
        }

        if (!fs::is_directory(ToPath(path), fsError))
        {
            error = "pasta nao encontrada: " + path;
            return false;
        }

        EditorProject project;
        project.root = path;
        project.name = FromPath(ToPath(path).filename());
        project.game.name = project.name;

        std::ifstream file(ToPath(project.FilePath()), std::ios::binary);

        if (file)
        {
            std::stringstream text;
            text << file.rdbuf();

            Json json = Json::parse(text.str(), nullptr, false);

            if (json.is_discarded() || !json.is_object() || json.value("format", "") != "vertex-project")
            {
                error = project.FilePath() + " nao e um arquivo de projeto valido";
                return false;
            }

            const Vertex::FileVersion::Result version = Vertex::FileVersion::Upgrade("vertex-project", json);
            if (!version.ok)
            {
                error = project.FilePath() + ": " + version.error;
                return false;
            }
            project.fileVersion = version.fileVersion;
            project.savedBy = version.savedBy;
            project.newerFormat = version.newer;
            if (const std::string note = Vertex::FileVersion::Describe("vertex-project", version, project.FilePath()); !note.empty())
            {
                std::cout << note << "\n";
            }

            project.name = json.value("name", project.name);
            project.startScene = json.value("startScene", "");
            project.game.name = project.name;

            if (json.contains("game") && json["game"].is_object())
            {
                std::string gameError;
                project.game.LoadFromJson(json["game"].dump(), gameError);
            }
        }
        else
        {
            // Pasta comum vira projeto.
            project.startScene = FindFirstScene(path);

            if (project.startScene.empty())
            {
                project.startScene = "Scenes/main.vscene";
                fs::create_directories(ToPath(path) / "Scenes", fsError);

                if (!WriteStarterScene(project.ToAbsolute(project.startScene), error))
                {
                    return false;
                }
            }

            if (!project.Save(error))
            {
                return false;
            }
        }

        out = project;
        return true;
    }

    void EditorSettings::AddRecent(const std::string& projectRoot)
    {
        RemoveRecent(projectRoot);
        recentProjects.insert(recentProjects.begin(), projectRoot);

        if (recentProjects.size() > MaxRecent)
        {
            recentProjects.resize(MaxRecent);
        }
    }

    void EditorSettings::RemoveRecent(const std::string& projectRoot)
    {
        recentProjects.erase(std::remove(recentProjects.begin(), recentProjects.end(), projectRoot), recentProjects.end());
    }

    bool EditorSettings::Load(const std::string& path)
    {
        std::ifstream file(ToPath(path), std::ios::binary);

        if (!file)
        {
            return false;
        }

        std::stringstream text;
        text << file.rdbuf();

        const Json json = Json::parse(text.str(), nullptr, false);

        if (json.is_discarded() || !json.is_object())
        {
            return false;
        }

        recentProjects.clear();

        if (json.contains("recentProjects") && json["recentProjects"].is_array())
        {
            for (const Json& item : json["recentProjects"])
            {
                if (item.is_string() && recentProjects.size() < MaxRecent)
                {
                    recentProjects.push_back(item.get<std::string>());
                }
            }
        }

        auto readFloat = [&json](const char* key, float& target, float low, float high)
        {
            if (json.contains(key) && json[key].is_number())
            {
                target = std::clamp(json[key].get<float>(), low, high);
            }
        };

        readFloat("cameraSpeed", cameraSpeed, 0.5f, 200.0f);
        readFloat("snapMove", snapMove, 0.001f, 100.0f);
        readFloat("snapRotate", snapRotate, 0.1f, 180.0f);
        readFloat("snapScale", snapScale, 0.001f, 10.0f);
        readFloat("uiScale", uiScale, 0.75f, 4.0f);
        if (json.contains("touchMode") && json["touchMode"].is_string()) touchMode = json["touchMode"].get<std::string>();
        readFloat("assetThumbSize", assetThumbSize, 48.0f, 128.0f);
        assetGrid = json.value("assetGrid", assetGrid);

        // Tema: versoes antigas guardavam "lightTheme".
        if (json.contains("theme") && json["theme"].is_string()) theme = json["theme"].get<std::string>();
        else if (json.value("lightTheme", false)) theme = "Vertex Claro";

        auto readPairs = [&json](const char* key, std::vector<std::pair<std::string, std::string>>& out)
        {
            out.clear();

            if (json.contains(key) && json[key].is_object())
            {
                for (auto it = json[key].begin(); it != json[key].end(); ++it)
                {
                    if (it.value().is_string()) out.emplace_back(it.key(), it.value().get<std::string>());
                }
            }
        };

        readPairs("palette", paletteOverrides);
        readPairs("shortcuts", shortcuts);

        if (json.contains("assetFilter") && json["assetFilter"].is_number_integer()) assetFilter = std::clamp(json["assetFilter"].get<int>(), 0, 16);

        if (json.contains("window") && json["window"].is_object())
        {
            const Json& w = json["window"];
            windowX = w.value("x", windowX);
            windowY = w.value("y", windowY);
            windowWidth = std::clamp(w.value("width", windowWidth), 0, 16384);
            windowHeight = std::clamp(w.value("height", windowHeight), 0, 16384);
            windowMaximized = w.value("maximized", windowMaximized);
        }

        panels.clear();

        if (json.contains("panels") && json["panels"].is_object())
        {
            for (auto it = json["panels"].begin(); it != json["panels"].end(); ++it)
            {
                if (it.value().is_boolean()) panels.emplace_back(it.key(), it.value().get<bool>());
            }
        }

        wireframe = json.value("wireframe", wireframe);
        if (json.contains("autosaveMinutes") && json["autosaveMinutes"].is_number()) autosaveMinutes = std::clamp(json["autosaveMinutes"].get<float>(), 0.0f, 60.0f);
        if (json.contains("graphics") && json["graphics"].is_string()) graphics = json["graphics"].get<std::string>();
        if (json.contains("lastLayout") && json["lastLayout"].is_string()) lastLayout = json["lastLayout"].get<std::string>();

        showGrid = json.value("showGrid", showGrid);
        snap = json.value("snap", snap);

        return true;
    }

    bool EditorSettings::Save(const std::string& path) const
    {
        Json json;
        json["recentProjects"] = recentProjects;
        json["cameraSpeed"] = cameraSpeed;
        json["showGrid"] = showGrid;
        json["snap"] = snap;
        json["snapMove"] = snapMove;
        json["snapRotate"] = snapRotate;
        json["snapScale"] = snapScale;
        json["uiScale"] = uiScale;
        json["touchMode"] = touchMode;
        json["theme"] = theme;
        json["palette"] = Json::object();
        for (const auto& pair : paletteOverrides) json["palette"][pair.first] = pair.second;
        json["shortcuts"] = Json::object();
        for (const auto& pair : shortcuts) json["shortcuts"][pair.first] = pair.second;
        json["assetFilter"] = assetFilter;
        json["window"] = { { "x", windowX }, { "y", windowY }, { "width", windowWidth }, { "height", windowHeight }, { "maximized", windowMaximized } };
        json["panels"] = Json::object();
        for (const auto& pair : panels) json["panels"][pair.first] = pair.second;
        json["wireframe"] = wireframe;
        json["autosaveMinutes"] = autosaveMinutes;
        json["graphics"] = graphics;
        json["lastLayout"] = lastLayout;
        json["assetGrid"] = assetGrid;
        json["assetThumbSize"] = assetThumbSize;

        std::ofstream file(ToPath(path), std::ios::binary);

        if (!file)
        {
            return false;
        }

        file << json.dump(2) << "\n";
        return static_cast<bool>(file);
    }
}
