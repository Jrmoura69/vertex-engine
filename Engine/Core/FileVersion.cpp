#include "FileVersion.h"
#include "Version.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace Vertex::FileVersion
{
    namespace
    {
        struct FormatInfo
        {
            const char* id;
            int current;
            const char* name;
        };

        // Versao atual de cada tipo de arquivo. Mudou um formato? Suba o
        // numero aqui e registre a conversao em RegisterBuiltInMigrations.
        const FormatInfo Formats[] = {
            { "vertex-scene", 1, "cena" },
            { "vertex-prefab", 1, "prefab" },
            { "vertex-material", 1, "material" },
            { "vertex-project", 1, "projeto" },
            { "vertex-ui", 1, "tela de UI" },
            { "vertex-graph", 1, "script visual" },
            { "vertex-game", 1, "configuração do jogo" },
            { "vertex-save", 1, "save do jogo" },
        };

        struct Step
        {
            Migration migration;
            std::string description;
        };

        std::map<std::string, std::map<int, Step>>& Registry()
        {
            static std::map<std::string, std::map<int, Step>> registry;
            return registry;
        }

        // Conversoes que vem com a engine (nenhuma ainda: todos os formatos
        // estao na versao 1). Exemplo de como fica quando a cena for para a 2:
        //
        //     RegisterMigration("vertex-scene", 1, [](Json& root) { ...renomeia campos... },
        //                       "luzes: 'range' virou 'alcance'");
        void RegisterBuiltInMigrations()
        {
        }

        void EnsureBuiltIns()
        {
            static bool done = false;
            if (!done)
            {
                done = true;
                RegisterBuiltInMigrations();
            }
        }

        std::filesystem::path ToPath(const std::string& path)
        {
            return std::filesystem::path(std::u8string(path.begin(), path.end()));
        }
    }

    int CurrentVersion(const std::string& format)
    {
        for (const FormatInfo& info : Formats)
        {
            if (format == info.id) return info.current;
        }
        return 0;
    }

    std::string FormatName(const std::string& format)
    {
        for (const FormatInfo& info : Formats)
        {
            if (format == info.id) return info.name;
        }
        return format;
    }

    void RegisterMigration(const std::string& format, int from, Migration migration, const std::string& description)
    {
        EnsureBuiltIns();
        Registry()[format][from] = Step{ std::move(migration), description };
    }

    Result Upgrade(const std::string& format, Json& root, int currentVersion)
    {
        EnsureBuiltIns();

        Result result;
        result.currentVersion = currentVersion > 0 ? currentVersion : CurrentVersion(format);
        if (result.currentVersion <= 0) result.currentVersion = 1;

        if (!root.is_object())
        {
            result.ok = false;
            result.error = "o arquivo nao e um objeto JSON";
            return result;
        }

        // Sem "version": arquivo de antes do controle de versao = formato 1.
        result.fileVersion = 1;
        if (root.contains("version") && root["version"].is_number_integer())
        {
            result.fileVersion = std::max(1, root["version"].get<int>());
        }
        if (root.contains("engine") && root["engine"].is_string())
        {
            result.savedBy = root["engine"].get<std::string>();
        }

        if (result.fileVersion > result.currentVersion)
        {
            result.newer = true;
            return result;
        }

        const auto formatSteps = Registry().find(format);

        for (int version = result.fileVersion; version < result.currentVersion; ++version)
        {
            const Step* step = nullptr;
            if (formatSteps != Registry().end())
            {
                auto it = formatSteps->second.find(version);
                if (it != formatSteps->second.end()) step = &it->second;
            }

            if (!step)
            {
                result.ok = false;
                result.error = "falta a conversao de " + FormatName(format) + " do formato " + std::to_string(version) + " para " +
                               std::to_string(version + 1);
                return result;
            }

            step->migration(root);
            result.steps.push_back(std::to_string(version) + " -> " + std::to_string(version + 1) + ": " + step->description);
            root["version"] = version + 1;
        }

        result.upgraded = !result.steps.empty();
        return result;
    }

    Result Upgrade(const std::string& format, nlohmann::json& root, int currentVersion)
    {
        Json ordered = root;
        Result result = Upgrade(format, ordered, currentVersion);
        if (result.upgraded) root = nlohmann::json(ordered);
        return result;
    }

    std::string Describe(const std::string& format, const Result& result, const std::string& file)
    {
        const std::string what = FormatName(format) + " " + file;

        if (!result.ok)
        {
            return what + ": " + result.error;
        }

        if (result.newer)
        {
            return what + " foi salvo por uma engine mais nova (" + (result.savedBy.empty() ? std::string("?") : result.savedBy) +
                   ", formato " + std::to_string(result.fileVersion) + "; esta usa o " + std::to_string(result.currentVersion) +
                   "). Campos novos serao ignorados; o original e guardado antes de salvar por cima.";
        }

        if (result.upgraded)
        {
            std::string text = what + " convertido do formato " + std::to_string(result.fileVersion) + " para o " +
                               std::to_string(result.currentVersion) + " (o original fica guardado ao salvar)";
            for (const std::string& step : result.steps) text += "\n  " + step;
            return text;
        }

        return {};
    }

    void Stamp(Json& root, const std::string& format, int currentVersion)
    {
        const int version = currentVersion > 0 ? currentVersion : std::max(1, CurrentVersion(format));

        // Topo do arquivo: format, version, engine (nessa ordem), depois o resto.
        Json stamped = Json::object();
        stamped["format"] = format;
        stamped["version"] = version;
        stamped["engine"] = EngineVersion;
        if (root.is_object())
        {
            for (auto it = root.begin(); it != root.end(); ++it)
            {
                if (it.key() != "format" && it.key() != "version" && it.key() != "engine") stamped[it.key()] = it.value();
            }
        }
        root = std::move(stamped);
    }

    void Stamp(nlohmann::json& root, const std::string& format, int currentVersion)
    {
        root["format"] = format;
        root["version"] = currentVersion > 0 ? currentVersion : std::max(1, CurrentVersion(format));
        root["engine"] = EngineVersion;
    }

    int ReadFileVersion(const std::string& path)
    {
        std::ifstream file(ToPath(path), std::ios::binary);
        if (!file) return 0;

        // A engine grava "version" no topo: basta o comeco do arquivo (cenas com
        // terreno podem ter megabytes).
        std::string head(4096, '\0');
        file.read(head.data(), static_cast<std::streamsize>(head.size()));
        head.resize(static_cast<size_t>(file.gcount()));
        const size_t key = head.find("\"version\"");
        if (key != std::string::npos)
        {
            size_t p = head.find(':', key);
            if (p != std::string::npos)
            {
                ++p;
                while (p < head.size() && (head[p] == ' ' || head[p] == '\t' || head[p] == '\n' || head[p] == '\r')) ++p;
                int value = 0;
                bool digits = false;
                while (p < head.size() && head[p] >= '0' && head[p] <= '9') { value = value * 10 + (head[p] - '0'); ++p; digits = true; }
                if (digits) return std::max(1, value);
            }
        }

        file.clear();
        file.seekg(0);
        std::stringstream text;
        text << file.rdbuf();
        const Json root = Json::parse(text.str(), nullptr, false);
        if (root.is_discarded() || !root.is_object()) return 0;
        if (!root.contains("version") || !root["version"].is_number_integer()) return 1;
        return std::max(1, root["version"].get<int>());
    }

    std::string BackupBeforeOverwrite(const std::string& path, int currentVersion)
    {
        std::error_code error;
        if (!std::filesystem::is_regular_file(ToPath(path), error)) return {};

        const int version = ReadFileVersion(path);
        if (version == 0 || version == currentVersion) return {};

        const std::string backup = path + ".v" + std::to_string(version) + ".bak";
        if (std::filesystem::exists(ToPath(backup), error)) return backup;   // ja guardado antes

        std::filesystem::copy_file(ToPath(path), ToPath(backup), error);
        return error ? std::string() : backup;
    }
}
