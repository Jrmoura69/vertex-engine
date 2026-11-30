#include "Settings.h"
#include "FileSystem.h"

#include <SDL3/SDL.h>

#include <json.hpp>

#include <algorithm>
#include <fstream>
#include <iostream>

namespace Vertex
{
    namespace
    {
        using Json = nlohmann::json;

        // Le "grupo.chave" se existir e for do tipo certo; senao mantem
        // o valor que 'target' ja tinha.
        void Read(const Json& root, const char* group, const char* key, int& target)
        {
            const auto g = root.find(group);

            if (g != root.end() && g->is_object())
            {
                const auto v = g->find(key);

                if (v != g->end() && v->is_number())
                {
                    target = v->get<int>();
                }
            }
        }

        void Read(const Json& root, const char* group, const char* key, float& target)
        {
            const auto g = root.find(group);

            if (g != root.end() && g->is_object())
            {
                const auto v = g->find(key);

                if (v != g->end() && v->is_number())
                {
                    target = v->get<float>();
                }
            }
        }

        void Read(const Json& root, const char* group, const char* key, bool& target)
        {
            const auto g = root.find(group);

            if (g != root.end() && g->is_object())
            {
                const auto v = g->find(key);

                if (v != g->end() && v->is_boolean())
                {
                    target = v->get<bool>();
                }
            }
        }
    }

    std::string Settings::DefaultPath()
    {
        return FileSystem::UserDataPath("vertex_settings.json");
    }

    bool Settings::Load(const std::string& path)
    {
        std::ifstream file(path);

        if (!file.is_open())
        {
            return false; // primeira execucao: normal
        }

        // 'false' no fim: em vez de lancar excecao, devolve um valor
        // "descartado" quando o texto nao e JSON valido.
        const Json root = Json::parse(file, nullptr, false);

        if (root.is_discarded() || !root.is_object())
        {
            std::cerr << "Settings: " << path << " esta invalido; usando os valores padrao.\n";
            return false;
        }

        Read(root, "window", "width", windowWidth);
        Read(root, "window", "height", windowHeight);
        Read(root, "window", "vsync", vsync);

        Read(root, "audio", "master", masterVolume);
        Read(root, "audio", "music", musicVolume);
        Read(root, "audio", "musicOn", musicOn);

        Read(root, "debug", "colliders", showColliders);
        Read(root, "debug", "hud", showHud);

        // Protege contra valores absurdos digitados a mao.
        windowWidth = std::clamp(windowWidth, 320, 16384);
        windowHeight = std::clamp(windowHeight, 240, 16384);
        masterVolume = std::clamp(masterVolume, 0.0f, 2.0f);
        musicVolume = std::clamp(musicVolume, 0.0f, 2.0f);

        return true;
    }

    bool Settings::Save(const std::string& path) const
    {
        Json root;

        root["window"]["width"] = windowWidth;
        root["window"]["height"] = windowHeight;
        root["window"]["vsync"] = vsync;

        root["audio"]["master"] = masterVolume;
        root["audio"]["music"] = musicVolume;
        root["audio"]["musicOn"] = musicOn;

        root["debug"]["colliders"] = showColliders;
        root["debug"]["hud"] = showHud;

        std::ofstream file(path);

        if (!file.is_open())
        {
            std::cerr << "Settings: nao foi possivel gravar " << path << "\n";
            return false;
        }

        file << root.dump(4) << "\n"; // 4 = espacos de indentacao

        return file.good();
    }
}
