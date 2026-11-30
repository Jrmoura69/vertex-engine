#include "AndroidFiles.h"

#include "Core/FileSystem.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

namespace Vertex::Android
{
#if defined(SDL_PLATFORM_ANDROID)
    namespace
    {
        // Le um arquivo de dentro do APK (caminho relativo = AssetManager).
        bool ReadAsset(const std::string& path, std::string& out)
        {
            size_t size = 0;
            void* data = SDL_LoadFile(path.c_str(), &size);
            if (!data) return false;
            out.assign(static_cast<const char*>(data), size);
            SDL_free(data);
            return true;
        }
    }

    bool PrepareEngineFiles(std::string& error)
    {
        namespace fs = std::filesystem;
        const char* internal = SDL_GetAndroidInternalStoragePath();

        if (!internal)
        {
            error = std::string("sem a pasta interna do app: ") + SDL_GetError();
            return false;
        }

        const fs::path root = fs::path(internal) / "engine";
        std::string index;

        if (!ReadAsset("vertex_files.txt", index))
        {
            error = std::string("o APK nao tem vertex_files.txt: ") + SDL_GetError();
            return false;
        }

        std::istringstream lines(index);
        std::string stamp;
        std::getline(lines, stamp);

        std::string copied;
        {
            std::ifstream in(root / ".carimbo", std::ios::binary);
            std::getline(in, copied);
        }

        std::error_code ec;

        if (copied != stamp)
        {
            std::cout << "Android: copiando os arquivos da engine para " << root.string() << "...\n";
            int count = 0;
            std::string line;

            while (std::getline(lines, line))
            {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) continue;

                std::string data;
                if (!ReadAsset(line, data))
                {
                    error = "faltou no APK: " + line;
                    return false;
                }

                const fs::path target = root / line;
                fs::create_directories(target.parent_path(), ec);
                std::ofstream out(target, std::ios::binary | std::ios::trunc);
                out.write(data.data(), static_cast<std::streamsize>(data.size()));

                if (!out)
                {
                    error = "nao deu para gravar " + target.string();
                    return false;
                }
                ++count;
            }

            std::ofstream mark(root / ".carimbo", std::ios::binary | std::ios::trunc);
            mark << stamp << "\n";
            std::cout << "Android: " << count << " arquivos copiados.\n";
        }

        FileSystem::SetBasePath(root.string());
        fs::current_path(root, ec);
        return true;
    }

    std::string ProjectsFolder()
    {
        // Pasta do app no armazenamento "externo" (o usuario ve pelo
        // gerenciador de arquivos/USB em Android/data/<app>/files).
        const char* external = SDL_GetAndroidExternalStoragePath();
        const char* internal = SDL_GetAndroidInternalStoragePath();
        const char* base = external ? external : internal;
        return base ? (std::filesystem::path(base) / "Projetos").string() : std::string();
    }
#else
    bool PrepareEngineFiles(std::string& error)
    {
        error.clear();
        return true;
    }

    std::string ProjectsFolder()
    {
        return std::string();
    }
#endif
}
