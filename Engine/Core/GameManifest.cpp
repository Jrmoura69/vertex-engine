#include "GameManifest.h"

#include <json.hpp>

#include "FileVersion.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Vertex
{
    namespace
    {
        using Json = nlohmann::ordered_json;

        std::filesystem::path Utf8Path(const std::string& text)
        {
            return std::filesystem::path(std::u8string(text.begin(), text.end()));
        }
    }

    bool GameManifest::LoadFromJson(const std::string& text, std::string& error)
    {
        Json json = Json::parse(text, nullptr, false);

        if (json.is_discarded() || !json.is_object())
        {
            error = "nao e um JSON valido";
            return false;
        }

        if (json.contains("format") && json["format"] != "vertex-game")
        {
            error = "nao e um arquivo 'vertex-game'";
            return false;
        }

        const FileVersion::Result version = FileVersion::Upgrade("vertex-game", json);
        if (!version.ok)
        {
            error = version.error;
            return false;
        }

        name = json.value("name", name);
        gameVersion = json.value("gameVersion", gameVersion);
        startScene = json.value("startScene", startScene);
        width = std::clamp(json.value("width", width), 320, 16384);
        height = std::clamp(json.value("height", height), 240, 16384);
        fullscreen = json.value("fullscreen", fullscreen);
        vsync = json.value("vsync", vsync);
        icon = json.value("icon", icon);
        loadingImage = json.value("loadingImage", loadingImage);
        packed = json.value("packed", packed);

        return true;
    }

    std::string GameManifest::ToJson() const
    {
        Json json;
        FileVersion::Stamp(json, "vertex-game");
        json["name"] = name;
        json["gameVersion"] = gameVersion;
        json["startScene"] = startScene;
        json["width"] = width;
        json["height"] = height;
        json["fullscreen"] = fullscreen;
        json["vsync"] = vsync;
        json["icon"] = icon;
        if (!loadingImage.empty()) json["loadingImage"] = loadingImage;
        json["packed"] = packed;
        return json.dump(2) + "\n";
    }

    bool GameManifest::Load(const std::string& path, std::string& error)
    {
        std::ifstream file(Utf8Path(path), std::ios::binary);

        if (!file)
        {
            error = "arquivo nao encontrado: " + path;
            return false;
        }

        std::stringstream text;
        text << file.rdbuf();

        if (!LoadFromJson(text.str(), error))
        {
            error = path + ": " + error;
            return false;
        }

        return true;
    }

    bool GameManifest::Save(const std::string& path, std::string& error) const
    {
        std::ofstream file(Utf8Path(path), std::ios::binary);

        if (!file)
        {
            error = "nao foi possivel gravar " + path;
            return false;
        }

        file << ToJson();
        return static_cast<bool>(file);
    }

    std::string GameManifest::SafeFileName(const std::string& gameName)
    {
        std::string result;

        for (unsigned char c : gameName)
        {
            if (std::isalnum(c) || c == '-' || c == '_' || c >= 0x80)
            {
                result += static_cast<char>(c);
            }
            else if ((c == ' ' || c == '.') && !result.empty() && result.back() != '_')
            {
                result += '_';
            }
        }

        while (!result.empty() && result.back() == '_')
        {
            result.pop_back();
        }

        return result.empty() ? std::string("Jogo") : result;
    }
}
