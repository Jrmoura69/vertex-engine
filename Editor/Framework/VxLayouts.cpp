#include "VxLayouts.h"

#include "../EditorPaths.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    void VxLayoutStore::SetFolder(const std::string& newFolder)
    {
        folder = newFolder;
        std::error_code error;
        fs::create_directories(ToPath(folder), error);
    }

    std::string VxLayoutStore::SanitizeName(const std::string& name)
    {
        std::string out;

        for (unsigned char c : name)
        {
            // Letras (inclusive acentuadas em UTF-8), numeros, espaco, - e _.
            if (c >= 0x80 || std::isalnum(c) || c == ' ' || c == '-' || c == '_')
            {
                out += static_cast<char>(c);
            }
        }

        // Sem espacos nas pontas e no maximo 48 bytes.
        while (!out.empty() && out.front() == ' ') out.erase(out.begin());
        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (out.size() > 48) out.resize(48);
        return out;
    }

    std::string VxLayoutStore::PathFor(const std::string& name) const
    {
        return FromPath(ToPath(folder) / ToPath(SanitizeName(name) + ".vlayout"));
    }

    bool VxLayoutStore::Save(const std::string& name, const std::string& content, std::string* error)
    {
        if (folder.empty() || SanitizeName(name).empty())
        {
            if (error) *error = "nome invalido";
            return false;
        }

        std::ofstream out(ToPath(PathFor(name)), std::ios::binary | std::ios::trunc);

        if (!out)
        {
            if (error) *error = "nao foi possivel gravar " + PathFor(name);
            return false;
        }

        out << content;
        return static_cast<bool>(out);
    }

    bool VxLayoutStore::Load(const std::string& name, std::string& content) const
    {
        std::ifstream in(ToPath(PathFor(name)), std::ios::binary);

        if (!in || SanitizeName(name).empty())
        {
            return false;
        }

        std::stringstream buffer;
        buffer << in.rdbuf();
        content = buffer.str();
        return true;
    }

    bool VxLayoutStore::Remove(const std::string& name)
    {
        std::error_code error;
        return !SanitizeName(name).empty() && fs::remove(ToPath(PathFor(name)), error);
    }

    bool VxLayoutStore::Exists(const std::string& name) const
    {
        std::error_code error;
        return !SanitizeName(name).empty() && fs::exists(ToPath(PathFor(name)), error);
    }

    std::vector<std::string> VxLayoutStore::List() const
    {
        std::vector<std::string> names;
        std::error_code error;

        if (folder.empty() || !fs::exists(ToPath(folder), error))
        {
            return names;
        }

        for (const auto& entry : fs::directory_iterator(ToPath(folder), error))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".vlayout")
            {
                names.push_back(FromPath(entry.path().stem()));
            }
        }

        std::sort(names.begin(), names.end());
        return names;
    }
}
