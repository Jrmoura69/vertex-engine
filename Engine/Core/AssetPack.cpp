#include "AssetPack.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace Vertex
{
    namespace AssetPack
    {
        namespace
        {
            constexpr char Magic[4] = { 'V', 'P', 'A', 'K' };
            constexpr std::uint32_t Version = 1;

            fs::path Utf8Path(const std::string& text)
            {
                return fs::path(std::u8string(text.begin(), text.end()));
            }

            template <typename T>
            void WriteValue(std::ofstream& out, T value)
            {
                unsigned char bytes[sizeof(T)];

                for (size_t i = 0; i < sizeof(T); ++i)
                {
                    bytes[i] = static_cast<unsigned char>((static_cast<std::uint64_t>(value) >> (8 * i)) & 0xFF);
                }

                out.write(reinterpret_cast<const char*>(bytes), sizeof(T));
            }

            template <typename T>
            bool ReadValue(std::ifstream& in, T& value)
            {
                unsigned char bytes[sizeof(T)];

                if (!in.read(reinterpret_cast<char*>(bytes), sizeof(T)))
                {
                    return false;
                }

                std::uint64_t result = 0;

                for (size_t i = 0; i < sizeof(T); ++i)
                {
                    result |= static_cast<std::uint64_t>(bytes[i]) << (8 * i);
                }

                value = static_cast<T>(result);
                return true;
            }

            // Nome seguro: sem "..", sem caminho absoluto.
            bool SafeName(const std::string& name)
            {
                if (name.empty() || name[0] == '/' || name[0] == '\\' || name.find(':') != std::string::npos)
                {
                    return false;
                }

                for (const auto& part : Utf8Path(name))
                {
                    if (part == "..")
                    {
                        return false;
                    }
                }

                return true;
            }

            bool ReadHeader(std::ifstream& in, std::vector<Entry>& out, std::string& error)
            {
                char magic[4] = {};
                std::uint32_t version = 0;
                std::uint32_t count = 0;

                if (!in.read(magic, 4) || std::string(magic, 4) != std::string(Magic, 4))
                {
                    error = "nao e um pacote da Vertex (Data.vpak)";
                    return false;
                }

                if (!ReadValue(in, version) || version != Version || !ReadValue(in, count) || count > 1000000)
                {
                    error = "versao do pacote nao suportada";
                    return false;
                }

                out.clear();
                out.reserve(count);

                for (std::uint32_t i = 0; i < count; ++i)
                {
                    std::uint32_t length = 0;
                    Entry entry;

                    if (!ReadValue(in, length) || length == 0 || length > 4096)
                    {
                        error = "pacote corrompido (nome)";
                        return false;
                    }

                    entry.name.resize(length);

                    if (!in.read(entry.name.data(), length) || !ReadValue(in, entry.size) || !SafeName(entry.name))
                    {
                        error = "pacote corrompido (indice)";
                        return false;
                    }

                    out.push_back(std::move(entry));
                }

                return true;
            }
        }

        bool Write(const std::string& packPath, const std::vector<Entry>& files, std::string& error)
        {
            std::vector<Entry> entries = files;

            for (Entry& entry : entries)
            {
                std::error_code fsError;
                entry.size = static_cast<std::uint64_t>(fs::file_size(Utf8Path(entry.source), fsError));

                if (fsError)
                {
                    error = "nao foi possivel ler " + entry.source;
                    return false;
                }

                if (!SafeName(entry.name))
                {
                    error = "nome invalido no pacote: " + entry.name;
                    return false;
                }
            }

            std::ofstream out(Utf8Path(packPath), std::ios::binary | std::ios::trunc);

            if (!out)
            {
                error = "nao foi possivel criar " + packPath;
                return false;
            }

            out.write(Magic, 4);
            WriteValue<std::uint32_t>(out, Version);
            WriteValue<std::uint32_t>(out, static_cast<std::uint32_t>(entries.size()));

            for (const Entry& entry : entries)
            {
                WriteValue<std::uint32_t>(out, static_cast<std::uint32_t>(entry.name.size()));
                out.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
                WriteValue<std::uint64_t>(out, entry.size);
            }

            std::vector<char> buffer(1 << 16);

            for (const Entry& entry : entries)
            {
                std::ifstream in(Utf8Path(entry.source), std::ios::binary);
                std::uint64_t remaining = entry.size;

                while (remaining > 0 && in)
                {
                    const std::streamsize chunk = static_cast<std::streamsize>(std::min<std::uint64_t>(remaining, buffer.size()));
                    in.read(buffer.data(), chunk);
                    out.write(buffer.data(), in.gcount());
                    remaining -= static_cast<std::uint64_t>(in.gcount());

                    if (in.gcount() == 0)
                    {
                        break;
                    }
                }

                if (remaining != 0)
                {
                    error = "erro lendo " + entry.source;
                    return false;
                }
            }

            if (!out)
            {
                error = "erro gravando " + packPath;
                return false;
            }

            return true;
        }

        bool List(const std::string& packPath, std::vector<Entry>& out, std::string& error)
        {
            std::ifstream in(Utf8Path(packPath), std::ios::binary);

            if (!in)
            {
                error = "nao foi possivel abrir " + packPath;
                return false;
            }

            return ReadHeader(in, out, error);
        }

        bool Extract(const std::string& packPath, const std::string& folder, std::string& error, int* fileCount)
        {
            std::ifstream in(Utf8Path(packPath), std::ios::binary);

            if (!in)
            {
                error = "nao foi possivel abrir " + packPath;
                return false;
            }

            std::vector<Entry> entries;

            if (!ReadHeader(in, entries, error))
            {
                return false;
            }

            std::vector<char> buffer(1 << 16);

            for (const Entry& entry : entries)
            {
                const fs::path target = Utf8Path(folder) / Utf8Path(entry.name);
                std::error_code fsError;
                fs::create_directories(target.parent_path(), fsError);

                std::ofstream out(target, std::ios::binary | std::ios::trunc);

                if (!out)
                {
                    error = "nao foi possivel criar " + target.string();
                    return false;
                }

                std::uint64_t remaining = entry.size;

                while (remaining > 0)
                {
                    const std::streamsize chunk = static_cast<std::streamsize>(std::min<std::uint64_t>(remaining, buffer.size()));

                    if (!in.read(buffer.data(), chunk))
                    {
                        error = "pacote cortado (termina antes de " + entry.name + ")";
                        return false;
                    }

                    out.write(buffer.data(), chunk);
                    remaining -= static_cast<std::uint64_t>(chunk);
                }
            }

            if (fileCount)
            {
                *fileCount = static_cast<int>(entries.size());
            }

            return true;
        }
    }
}
