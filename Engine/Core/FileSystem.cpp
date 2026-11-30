#include "FileSystem.h"

#include <SDL3/SDL.h>
#include <cstdio>

#include <fstream>
#include <sstream>
#include <vector>

namespace Vertex
{
    namespace FileSystem
    {
        namespace
        {
            std::string& BasePathOverride()
            {
                static std::string path;
                return path;
            }
        }

        const char* BasePath()
        {
            const std::string& custom = BasePathOverride();
            return custom.empty() ? SDL_GetBasePath() : custom.c_str();
        }

        void SetBasePath(const std::string& path)
        {
            BasePathOverride() = path.empty() || path.back() == '/' ? path : path + "/";
        }

        bool Exists(const std::string& path)
        {
            std::ifstream file(path, std::ios::binary);
            return file.good();
        }

        std::string ResolvePath(const std::string& relativePath)
        {
            if (relativePath.empty() || Exists(relativePath))
            {
                return relativePath;
            }

            const char* basePath = BasePath(); // termina com '/' ou '\'

            if (basePath)
            {
                std::string prefix = basePath;

                for (int level = 0; level <= 3; ++level)
                {
                    const std::string candidate = prefix + relativePath;

                    if (Exists(candidate))
                    {
                        return candidate;
                    }

                    prefix += "../";
                }
            }

            return relativePath;
        }

        std::string NormalizePath(const std::string& path)
        {
            std::string input = path;

            for (char& c : input)
            {
                if (c == '\\')
                {
                    c = '/';
                }
            }

            std::vector<std::string> pieces;
            size_t start = 0;

            while (start <= input.size())
            {
                size_t end = input.find('/', start);

                if (end == std::string::npos)
                {
                    end = input.size();
                }

                const std::string piece = input.substr(start, end - start);

                if (piece == ".." && !pieces.empty() && pieces.back() != ".." && !pieces.back().empty())
                {
                    pieces.pop_back();
                }
                else if (piece != "." && !(piece.empty() && start != 0))
                {
                    pieces.push_back(piece);
                }

                start = end + 1;
            }

            std::string result;

            for (size_t i = 0; i < pieces.size(); ++i)
            {
                if (i > 0)
                {
                    result += '/';
                }

                result += pieces[i];
            }

            return result;
        }

        std::string ResolveWritePath(const std::string& path)
        {
            const std::string existing = ResolvePath(path);

            if (Exists(existing) || path.empty())
            {
                return existing;
            }

            const bool absolute =
                path[0] == '/' || path[0] == '\\' || (path.size() > 1 && path[1] == ':');

            const char* basePath = BasePath();

            return (absolute || !basePath) ? path : std::string(basePath) + path;
        }

        std::string UserDataPath(const std::string& fileName)
        {
            static const std::string folder = []()
            {
                const char* base = BasePath();

                if (base)
                {
                    // Da para gravar ao lado do executavel?
                    const std::string probe = std::string(base) + ".vertex_escrita";
                    std::FILE* file = std::fopen(probe.c_str(), "wb");

                    if (file)
                    {
                        std::fclose(file);
                        std::remove(probe.c_str());
                        return std::string(base);
                    }
                }

                char* pref = SDL_GetPrefPath("Vertex", "Engine");
                std::string path = pref ? std::string(pref) : std::string(base ? base : "");
                SDL_free(pref);
                return path;
            }();

            return folder + fileName;
        }

        bool ReadTextFile(const std::string& path, std::string& outContent)
        {
            std::ifstream file(path, std::ios::binary);

            if (!file.is_open())
            {
                return false;
            }

            std::stringstream stream;
            stream << file.rdbuf();
            outContent = stream.str();

            return true;
        }
    }
}
