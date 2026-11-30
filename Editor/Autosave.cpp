#include "Autosave.h"

#include "EditorPaths.h"
#include "Core/Version.h"

#include <json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        std::int64_t Now()
        {
            return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        }

        bool ReadAll(const fs::path& path, std::string& out)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file) return false;
            std::stringstream text;
            text << file.rdbuf();
            out = text.str();
            return true;
        }

        // Grava num .tmp e renomeia: o arquivo antigo so some quando o novo esta inteiro.
        bool WriteAtomic(const fs::path& path, const std::string& text)
        {
            fs::path temp = path;
            temp += ".tmp";
            {
                std::ofstream file(temp, std::ios::binary | std::ios::trunc);
                if (!file) return false;
                file << text;
                file.flush();
                if (!file) return false;
            }
            std::error_code error;
            fs::rename(temp, path, error);
            if (error)
            {
                // Windows antigo nao troca por cima: apaga e tenta de novo.
                fs::remove(path, error);
                fs::rename(temp, path, error);
            }
            return !error;
        }
    }

    std::string Autosave::Folder(const std::string& projectRoot)
    {
        return projectRoot + "/.vertex/autosave";
    }

    std::string Autosave::LockPath(const std::string& projectRoot)
    {
        return projectRoot + "/.vertex/session.lock";
    }

    std::int64_t Autosave::CurrentProcess()
    {
#if defined(_WIN32)
        return static_cast<std::int64_t>(GetCurrentProcessId());
#else
        return static_cast<std::int64_t>(getpid());
#endif
    }

    bool Autosave::ProcessAlive(std::int64_t pid)
    {
        if (pid <= 0) return false;
#if defined(_WIN32)
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
        if (!process) return false;
        DWORD code = 0;
        const bool alive = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
        CloseHandle(process);
        return alive;
#else
        return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
    }

    bool Autosave::BeginSession(const std::string& projectRoot)
    {
        EndSession(false);
        otherEditor = false;
        timer = 0.0f;
        lastSave = 0;

        const fs::path lock = ToPath(LockPath(projectRoot));
        std::string text;

        if (ReadAll(lock, text))
        {
            const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
            const std::int64_t pid = json.is_object() ? json.value("pid", std::int64_t(0)) : 0;

            if (pid != CurrentProcess() && ProcessAlive(pid))
            {
                otherEditor = true;   // outro editor esta com o projeto aberto
                return false;
            }
        }

        std::error_code error;
        fs::create_directories(lock.parent_path(), error);

        nlohmann::json json;
        json["pid"] = CurrentProcess();
        json["started"] = Now();
        json["engine"] = Vertex::EngineVersion;

        if (!WriteAtomic(lock, json.dump(2) + "\n"))
        {
            return false;
        }

        root = projectRoot;
        return true;
    }

    void Autosave::EndSession(bool discard)
    {
        if (root.empty()) return;

        if (discard) RemoveAll();

        std::error_code error;
        fs::remove(ToPath(LockPath(root)), error);
        root.clear();
    }

    std::string Autosave::FileNameFor(const std::string& sceneRelative)
    {
        if (sceneRelative.empty()) return "_cena_nova.vscene";

        std::string name;
        for (char c : sceneRelative)
        {
            name += (c == '/' || c == '\\' || c == ':') ? '_' : c;
        }
        if (fs::path(name).extension() != ".vscene") name += ".vscene";
        return name;
    }

    bool Autosave::Write(const std::string& sceneRelative, const std::string& sceneText)
    {
        if (root.empty() || sceneText.empty()) return false;

        const fs::path folder = ToPath(Folder(root));
        std::error_code error;
        fs::create_directories(folder, error);

        const std::string name = FileNameFor(sceneRelative);
        nlohmann::json meta;
        meta["scene"] = sceneRelative;
        meta["savedAt"] = Now();
        meta["engine"] = Vertex::EngineVersion;

        // Cena primeiro, depois o .json: sem .json a copia nao aparece.
        if (!WriteAtomic(folder / ToPath(name), sceneText) || !WriteAtomic(folder / ToPath(name + ".json"), meta.dump(2) + "\n"))
        {
            return false;
        }

        lastSave = meta["savedAt"].get<std::int64_t>();
        timer = 0.0f;
        return true;
    }

    void Autosave::Remove(const std::string& sceneRelative)
    {
        if (root.empty()) return;
        const fs::path base = ToPath(Folder(root)) / ToPath(FileNameFor(sceneRelative));
        fs::path meta = base;
        meta += ".json";
        std::error_code error;
        fs::remove(meta, error);
        fs::remove(base, error);
    }

    void Autosave::RemoveAll()
    {
        if (root.empty()) return;
        std::error_code error;
        fs::remove_all(ToPath(Folder(root)), error);
        lastSave = 0;
    }

    bool Autosave::Tick(float seconds, float intervalMinutes)
    {
        if (root.empty() || intervalMinutes <= 0.0f) return false;
        timer += seconds;
        return timer >= intervalMinutes * 60.0f;
    }

    std::vector<RecoveryEntry> Autosave::FindRecoverable(const std::string& projectRoot)
    {
        std::vector<RecoveryEntry> entries;
        const fs::path folder = ToPath(Folder(projectRoot));
        std::error_code error;

        if (!fs::is_directory(folder, error)) return entries;

        std::vector<fs::path> stale;

        for (const auto& item : fs::directory_iterator(folder, error))
        {
            const fs::path path = item.path();
            if (path.extension() != ".json") continue;

            fs::path scenePath = path;
            scenePath.replace_extension();   // "Scenes_main.vscene.json" -> "Scenes_main.vscene"

            std::string text;
            if (!fs::exists(scenePath, error) || !ReadAll(path, text))
            {
                stale.push_back(path);
                continue;
            }

            const nlohmann::json meta = nlohmann::json::parse(text, nullptr, false);
            if (!meta.is_object())
            {
                stale.push_back(path);
                continue;
            }

            RecoveryEntry entry;
            entry.autosaveFile = FromPath(scenePath);
            entry.scene = meta.value("scene", std::string());
            entry.savedAt = meta.value("savedAt", std::int64_t(0));
            entry.engine = meta.value("engine", std::string());

            // A cena foi salva depois da copia: a copia nao tem nada a mais.
            if (!entry.scene.empty())
            {
                const fs::path real = ToPath(projectRoot) / ToPath(entry.scene);
                if (fs::exists(real, error) && fs::last_write_time(real, error) >= fs::last_write_time(scenePath, error))
                {
                    stale.push_back(path);
                    stale.push_back(scenePath);
                    continue;
                }
            }

            entries.push_back(entry);
        }

        for (const fs::path& path : stale) fs::remove(path, error);

        // Mais nova primeiro.
        std::sort(entries.begin(), entries.end(), [](const RecoveryEntry& a, const RecoveryEntry& b) { return a.savedAt > b.savedAt; });
        return entries;
    }

    std::string Autosave::FormatTime(std::int64_t seconds)
    {
        const std::time_t t = static_cast<std::time_t>(seconds);
        std::tm local{};
#if defined(_WIN32)
        localtime_s(&local, &t);
#else
        localtime_r(&t, &local);
#endif
        char text[32];
        std::snprintf(text, sizeof(text), "%02d/%02d %02d:%02d", local.tm_mday, local.tm_mon + 1, local.tm_hour, local.tm_min);
        return text;
    }
}
