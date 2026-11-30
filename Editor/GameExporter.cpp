#include "GameExporter.h"

#include "EditorPaths.h"

#include "Core/AssetPack.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        std::string Lower(std::string text)
        {
            for (char& c : text)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            return text;
        }

        std::string Extension(const std::string& path)
        {
            const size_t slash = path.find_last_of('/');
            const size_t dot = path.find_last_of('.');

            if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
            {
                return "";
            }

            return Lower(path.substr(dot));
        }

        bool IsAssetExtension(const std::string& extension)
        {
            static const std::set<std::string> known = {
                ".vscene", ".vprefab", ".vui", ".vgraph", ".lua", ".obj", ".mtl", ".gltf", ".glb", ".bin",
                ".png", ".jpg", ".jpeg", ".bmp", ".tga", ".qoi", ".gif",
                ".wav", ".mp3", ".flac", ".ogg", ".ttf", ".otf"
            };

            return known.count(extension) > 0;
        }

        // "Assets\\x.png", "./Assets/x.png", "Assets/a/../x.png#image0" -> "Assets/x.png"
        std::string Normalize(std::string path)
        {
            const size_t hash = path.find('#');

            if (hash != std::string::npos)
            {
                path = path.substr(0, hash);
            }

            std::replace(path.begin(), path.end(), '\\', '/');

            if (path.empty())
            {
                return path;
            }

            std::string result = FromPath(ToPath(path).lexically_normal());

            while (result.rfind("./", 0) == 0)
            {
                result = result.substr(2);
            }

            return result;
        }

        std::string DirectoryOf(const std::string& path)
        {
            const size_t slash = path.find_last_of('/');
            return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
        }

        std::string UrlDecode(const std::string& text)
        {
            std::string result;

            for (size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])) &&
                    std::isxdigit(static_cast<unsigned char>(text[i + 2])))
                {
                    result += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
                    i += 2;
                }
                else
                {
                    result += text[i];
                }
            }

            return result;
        }

        bool ReadFile(const std::string& path, std::string& out)
        {
            std::ifstream file(ToPath(path), std::ios::binary);

            if (!file)
            {
                return false;
            }

            std::stringstream text;
            text << file.rdbuf();
            out = text.str();
            return true;
        }

        bool IsRegularFile(const fs::path& path)
        {
            std::error_code error;
            return fs::is_regular_file(path, error);
        }

        // Textos entre aspas de um script Lua (ignora comentarios "--").
        std::vector<std::string> LuaStrings(const std::string& code)
        {
            std::vector<std::string> result;
            size_t i = 0;

            while (i < code.size())
            {
                const char c = code[i];

                if (c == '-' && i + 1 < code.size() && code[i + 1] == '-')
                {
                    // Comentario de bloco --[[ ... ]] ou de linha.
                    if (code.compare(i, 4, "--[[") == 0)
                    {
                        const size_t end = code.find("]]", i + 4);
                        i = end == std::string::npos ? code.size() : end + 2;
                    }
                    else
                    {
                        const size_t end = code.find('\n', i);
                        i = end == std::string::npos ? code.size() : end + 1;
                    }

                    continue;
                }

                if (c == '"' || c == '\'')
                {
                    std::string value;
                    ++i;

                    while (i < code.size() && code[i] != c && code[i] != '\n')
                    {
                        if (code[i] == '\\' && i + 1 < code.size())
                        {
                            ++i;
                        }

                        value += code[i];
                        ++i;
                    }

                    ++i;
                    result.push_back(value);
                    continue;
                }

                if (c == '[' && i + 1 < code.size() && code[i + 1] == '[')
                {
                    const size_t end = code.find("]]", i + 2);
                    result.push_back(code.substr(i + 2, (end == std::string::npos ? code.size() : end) - (i + 2)));
                    i = end == std::string::npos ? code.size() : end + 2;
                    continue;
                }

                ++i;
            }

            return result;
        }

        void JsonStrings(const nlohmann::json& json, std::vector<std::string>& out)
        {
            if (json.is_string())
            {
                out.push_back(json.get<std::string>());
            }
            else if (json.is_array() || json.is_object())
            {
                for (const auto& item : json)
                {
                    JsonStrings(item, out);
                }
            }
        }

        bool Inside(const fs::path& child, const fs::path& parent)
        {
            const fs::path relative = child.lexically_normal().lexically_relative(parent.lexically_normal());
            return !relative.empty() && *relative.begin() != "..";
        }

        // Copia arquivo (ou link simbolico, como os libSDL3.so.0 do Linux).
        bool CopyEntry(const fs::path& from, const fs::path& to, std::string& error)
        {
            std::error_code fsError;
            fs::create_directories(to.parent_path(), fsError);
            fs::remove(to, fsError);

            if (fs::is_symlink(from, fsError))
            {
                fs::create_symlink(fs::read_symlink(from, fsError), to, fsError);
            }
            else
            {
                fs::copy_file(from, to, fs::copy_options::overwrite_existing, fsError);
            }

            if (fsError)
            {
                error = "nao foi possivel copiar " + FromPath(from) + ": " + fsError.message();
                return false;
            }

            return true;
        }
    }

    std::vector<ExportedFile> CollectGameFiles(const ExportOptions& options, std::vector<std::string>& missing)
    {
        const fs::path project = ToPath(options.projectRoot);
        const fs::path engine = ToPath(options.engineFolder);
        const fs::path output = ToPath(options.outputFolder);

        std::map<std::string, ExportedFile> files;
        std::set<std::string> missingSet;
        std::deque<std::string> toScan;

        auto add = [&](const std::string& rawPath, bool mustExist)
        {
            const std::string name = Normalize(rawPath);

            if (name.empty() || name.rfind("..", 0) == 0 || ToPath(name).is_absolute() || files.count(name))
            {
                return;
            }

            ExportedFile file;
            file.name = name;

            if (IsRegularFile(project / ToPath(name)))
            {
                file.source = FromPath(project / ToPath(name));
            }
            else if (!options.engineFolder.empty() && IsRegularFile(engine / ToPath(name)))
            {
                file.source = FromPath(engine / ToPath(name));
                file.fromEngine = true;
            }
            else
            {
                if (mustExist)
                {
                    missingSet.insert(name);
                }

                return;
            }

            files[name] = file;

            const std::string extension = Extension(name);

            if (extension == ".vscene" || extension == ".vprefab" || extension == ".vui" || extension == ".vgraph" || extension == ".lua" ||
                extension == ".obj" || extension == ".mtl" || extension == ".gltf")
            {
                toScan.push_back(name);
            }
        };

        // 1. Tudo que e "codigo" do jogo: cenas, prefabs e scripts do projeto.
        std::error_code error;

        for (fs::recursive_directory_iterator it(project, fs::directory_options::skip_permission_denied, error), end;
             !error && it != end; it.increment(error))
        {
            const std::string name = FromPath(it->path().filename());
            const std::string lower = Lower(name);

            if (it->is_directory(error))
            {
                if (IsIgnoredFolder(name) || Inside(it->path(), output) || it->path() == output)
                {
                    it.disable_recursion_pending();
                }

                continue;
            }

            const std::string extension = Extension(lower);

            if (extension == ".vscene" || extension == ".vprefab" || extension == ".vui" || extension == ".vgraph" || extension == ".lua")
            {
                add(FromPath(fs::relative(it->path(), project, error)), true);
            }
        }

        // 2. O que a engine sempre precisa.
        if (!options.engineFolder.empty())
        {
            for (fs::directory_iterator it(engine / "Shaders", error), end; !error && it != end; it.increment(error))
            {
                if (it->is_regular_file(error))
                {
                    add("Shaders/" + FromPath(it->path().filename()), true);
                }
            }

            // SPIR-V do backend Vulkan (gerado no build em Shaders/spirv/<programa>/).
            // Sem ele o jogo exportado abre so com OpenGL. O vulkan.vert e so
            // um passo do build: fica de fora.
            error.clear();
            const fs::path spirv = engine / "Shaders" / "spirv";
            for (fs::recursive_directory_iterator it(spirv, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
            {
                if (it->is_regular_file(error) && FromPath(it->path().filename()) != "vulkan.vert")
                {
                    add("Shaders/spirv/" + FromPath(fs::relative(it->path(), spirv, error)), true);
                }
            }
            error.clear();
        }

        add("Assets/Fonts/DejaVuSans.ttf", false); // fonte do UI.Text
        add(options.manifest.startScene, true);

        if (!options.manifest.loadingImage.empty())
        {
            add(options.manifest.loadingImage, true);
        }

        if (!options.manifest.icon.empty())
        {
            add(options.manifest.icon, true);
        }

        // 3. Tudo o que esses arquivos citam (e o que os citados citam).
        while (!toScan.empty())
        {
            const std::string name = toScan.front();
            toScan.pop_front();

            const ExportedFile file = files[name];
            const std::string extension = Extension(name);
            const std::string folder = DirectoryOf(name);
            std::string text;

            if (!ReadFile(file.source, text))
            {
                continue;
            }

            if (extension == ".vscene" || extension == ".vprefab" || extension == ".vui" || extension == ".vgraph")
            {
                const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
                std::vector<std::string> strings;

                if (!json.is_discarded())
                {
                    JsonStrings(json, strings);
                }

                for (const std::string& value : strings)
                {
                    if (IsAssetExtension(Extension(Normalize(value))))
                    {
                        add(value, true);
                    }
                }
            }
            else if (extension == ".lua")
            {
                // Strings que sao caminhos de arquivo existentes ("Assets/Sounds/coin.wav").
                for (const std::string& value : LuaStrings(text))
                {
                    if (value.find('/') != std::string::npos && IsAssetExtension(Extension(Normalize(value))))
                    {
                        add(value, true);
                    }
                }
            }
            else if (extension == ".obj" || extension == ".mtl")
            {
                std::istringstream lines(text);
                std::string line;

                while (std::getline(lines, line))
                {
                    std::istringstream words(line);
                    std::string keyword;
                    words >> keyword;

                    const bool reference = keyword == "mtllib" || keyword.rfind("map_", 0) == 0 ||
                                           keyword == "bump" || keyword == "disp" || keyword == "norm" || keyword == "refl";

                    if (!reference)
                    {
                        continue;
                    }

                    // O nome e a ultima palavra (antes vem opcoes como -s 1 1 1).
                    std::string last;
                    std::string word;

                    while (words >> word)
                    {
                        last = word;
                    }

                    if (!last.empty())
                    {
                        add(folder + last, true);
                    }
                }
            }
            else if (extension == ".gltf")
            {
                const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);

                for (const char* key : { "buffers", "images" })
                {
                    if (json.is_discarded() || !json.contains(key) || !json[key].is_array())
                    {
                        continue;
                    }

                    for (const auto& item : json[key])
                    {
                        if (item.is_object() && item.contains("uri") && item["uri"].is_string())
                        {
                            const std::string uri = item["uri"].get<std::string>();

                            if (uri.rfind("data:", 0) != 0)
                            {
                                add(folder + UrlDecode(uri), true);
                            }
                        }
                    }
                }
            }
        }

        missing.assign(missingSet.begin(), missingSet.end());

        std::vector<ExportedFile> result;

        for (auto& pair : files)
        {
            result.push_back(pair.second);
        }

        return result;
    }

    std::string MakeInstallerScript(const Vertex::GameManifest& manifest, const std::string& gameFolderName)
    {
        const std::string safe = Vertex::GameManifest::SafeFileName(manifest.name);
        std::ostringstream iss;

        iss << "; Instalador de \"" << manifest.name << "\" (gerado pela Vertex Engine).\n"
            << ";\n"
            << "; 1. Instale o Inno Setup (gratuito): https://jrsoftware.org/isinfo.php\n"
            << "; 2. Abra este arquivo no Inno Setup e clique em Build > Compile (Ctrl+F9).\n"
            << "; 3. Sai o arquivo Instalar_" << safe << ".exe nesta mesma pasta.\n"
            << "\n"
            << "[Setup]\n"
            << "AppName=" << manifest.name << "\n"
            << "AppVersion=" << manifest.gameVersion << "\n"
            << "DefaultDirName={autopf}\\" << manifest.name << "\n"
            << "DefaultGroupName=" << manifest.name << "\n"
            << "OutputDir=.\n"
            << "OutputBaseFilename=Instalar_" << safe << "\n"
            << "UninstallDisplayIcon={app}\\" << safe << ".exe\n"
            << "Compression=lzma2\n"
            << "SolidCompression=yes\n"
            << "WizardStyle=modern\n"
            << "PrivilegesRequiredOverridesAllowed=dialog\n"
            << "\n"
            << "[Languages]\n"
            << "Name: \"brazilianportuguese\"; MessagesFile: \"compiler:Languages\\BrazilianPortuguese.isl\"\n"
            << "\n"
            << "[Tasks]\n"
            << "Name: \"desktopicon\"; Description: \"Criar atalho na area de trabalho\"; Flags: unchecked\n"
            << "\n"
            << "[Files]\n"
            << "Source: \"" << gameFolderName << "\\*\"; DestDir: \"{app}\"; Flags: recursesubdirs ignoreversion\n"
            << "\n"
            << "[Icons]\n"
            << "Name: \"{group}\\" << manifest.name << "\"; Filename: \"{app}\\" << safe << ".exe\"\n"
            << "Name: \"{group}\\Desinstalar " << manifest.name << "\"; Filename: \"{uninstallexe}\"\n"
            << "Name: \"{autodesktop}\\" << manifest.name << "\"; Filename: \"{app}\\" << safe << ".exe\"; Tasks: desktopicon\n"
            << "\n"
            << "[Run]\n"
            << "Filename: \"{app}\\" << safe << ".exe\"; Description: \"Jogar agora\"; Flags: nowait postinstall skipifsilent\n";

        return iss.str();
    }

    bool SetExecutableIcon(const std::string& exePath, const std::string& pngPath, std::string& error)
    {
#if defined(_WIN32)
        // PNG de no maximo 256x256 (o Windows aceita PNG dentro do icone).
        SDL_Surface* image = IMG_Load(pngPath.c_str());

        if (!image)
        {
            error = std::string("icone: ") + SDL_GetError();
            return false;
        }

        int width = image->w;
        int height = image->h;

        if (width > 256 || height > 256)
        {
            const float scale = 256.0f / static_cast<float>(std::max(width, height));
            width = std::max(1, static_cast<int>(width * scale));
            height = std::max(1, static_cast<int>(height * scale));

            SDL_Surface* scaled = SDL_ScaleSurface(image, width, height, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(image);
            image = scaled;

            if (!image)
            {
                error = std::string("icone: ") + SDL_GetError();
                return false;
            }
        }

        const std::string temporary = exePath + ".icone.png";
        const bool saved = IMG_SavePNG(image, temporary.c_str());
        SDL_DestroySurface(image);

        std::string png;

        if (!saved || !ReadFile(temporary, png))
        {
            error = "icone: nao foi possivel preparar o PNG";
            return false;
        }

        std::error_code fsError;
        fs::remove(ToPath(temporary), fsError);

#pragma pack(push, 2)
        struct GroupIconEntry
        {
            BYTE width, height, colors, reserved;
            WORD planes, bitCount;
            DWORD bytes;
            WORD id;
        };

        struct GroupIcon
        {
            WORD reserved, type, count;
            GroupIconEntry entry;
        };
#pragma pack(pop)

        const std::wstring wide = ToPath(exePath).wstring();

        HANDLE update = BeginUpdateResourceW(wide.c_str(), FALSE);

        if (!update)
        {
            error = "icone: nao foi possivel abrir o .exe para editar";
            return false;
        }

        const WORD language = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);

        GroupIcon group{};
        group.type = 1;
        group.count = 1;
        group.entry.width = static_cast<BYTE>(width >= 256 ? 0 : width);
        group.entry.height = static_cast<BYTE>(height >= 256 ? 0 : height);
        group.entry.planes = 1;
        group.entry.bitCount = 32;
        group.entry.bytes = static_cast<DWORD>(png.size());
        group.entry.id = 1;

        bool ok = UpdateResourceW(update, MAKEINTRESOURCEW(3) /* RT_ICON */, MAKEINTRESOURCEW(1), language,
                                  png.data(), static_cast<DWORD>(png.size())) != FALSE;

        ok = ok && UpdateResourceW(update, MAKEINTRESOURCEW(14) /* RT_GROUP_ICON */, MAKEINTRESOURCEW(1), language,
                                   &group, sizeof(group)) != FALSE;

        if (!EndUpdateResourceW(update, ok ? FALSE : TRUE) || !ok)
        {
            error = "icone: o Windows recusou a troca do icone do .exe";
            return false;
        }

        return true;
#else
        (void)exePath;
        (void)pngPath;
        error = "o icone do arquivo .exe so pode ser trocado no Windows (a janela do jogo usa o icone mesmo assim)";
        return false;
#endif
    }

    ExportReport ExportGame(const ExportOptions& options)
    {
        ExportReport report;

        const fs::path project = ToPath(options.projectRoot);
        const fs::path engine = ToPath(options.engineFolder);
        const fs::path output = ToPath(options.outputFolder);
        std::error_code fsError;

        // ---- Conferencias ----
        if (options.manifest.startScene.empty() || !IsRegularFile(project / ToPath(options.manifest.startScene)))
        {
            report.error = "escolha uma cena inicial que exista (Arquivo > Configuracoes do jogo)";
            return report;
        }

#if defined(_WIN32)
        const std::string playerName = "Vertex_Player.exe";
        const std::string exeName = Vertex::GameManifest::SafeFileName(options.manifest.name) + ".exe";
#else
        const std::string playerName = "Vertex_Player";
        const std::string exeName = Vertex::GameManifest::SafeFileName(options.manifest.name);
#endif

        const fs::path player = engine / playerName;

        if (!IsRegularFile(player))
        {
            report.error = "nao achei o " + playerName + " ao lado do editor (compile o alvo Vertex_Player)";
            return report;
        }

        if (output.empty() || output == project || Inside(project, output) || output == engine || Inside(engine, output))
        {
            report.error = "escolha outra pasta de saida (nao pode ser a do projeto, a do editor ou uma pasta que as contenha)";
            return report;
        }

        // Pasta existente: so limpa se for uma exportacao anterior.
        if (fs::exists(output, fsError) && !fs::is_empty(output, fsError))
        {
            if (!IsRegularFile(output / Vertex::GameManifest::FileName))
            {
                report.error = "a pasta " + FromPath(output) + " ja existe e nao e uma exportacao anterior; escolha uma pasta vazia";
                return report;
            }

            for (const auto& entry : fs::directory_iterator(output, fsError))
            {
                fs::remove_all(entry.path(), fsError);
            }
        }

        fs::create_directories(output, fsError);

        if (fsError)
        {
            report.error = "nao foi possivel criar " + FromPath(output) + ": " + fsError.message();
            return report;
        }

        // ---- Executavel e bibliotecas ----
        const fs::path exe = output / ToPath(exeName);

        if (!CopyEntry(player, exe, report.error))
        {
            return report;
        }

        fs::permissions(exe, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, fsError);
        report.executable = FromPath(exe);

        for (const auto& entry : fs::directory_iterator(engine, fsError))
        {
            const std::string name = FromPath(entry.path().filename());
            const std::string lower = Lower(name);

#if defined(_WIN32)
            const bool library = Extension(lower) == ".dll";
#elif defined(__APPLE__)
            const bool library = Extension(lower) == ".dylib";
#else
            const bool library = lower.rfind("lib", 0) == 0 && lower.find(".so") != std::string::npos;
#endif

            if (library && !CopyEntry(entry.path(), output / entry.path().filename(), report.error))
            {
                return report;
            }
        }

        // ---- Arquivos do jogo ----
        report.files = CollectGameFiles(options, report.missing);

        if (options.pack)
        {
            std::vector<Vertex::AssetPack::Entry> entries;

            for (const ExportedFile& file : report.files)
            {
                Vertex::AssetPack::Entry entry;
                entry.name = file.name;
                entry.source = file.source;
                entries.push_back(entry);
            }

            if (!Vertex::AssetPack::Write(FromPath(output / Vertex::GameManifest::PackName), entries, report.error))
            {
                return report;
            }
        }
        else
        {
            for (const ExportedFile& file : report.files)
            {
                if (!CopyEntry(ToPath(file.source), output / ToPath(file.name), report.error))
                {
                    return report;
                }
            }
        }

        // ---- game.vgame ----
        Vertex::GameManifest manifest = options.manifest;
        manifest.packed = options.pack;
        manifest.startScene = Normalize(manifest.startScene);
        manifest.icon = Normalize(manifest.icon);
        manifest.loadingImage = Normalize(manifest.loadingImage);

        if (!manifest.Save(FromPath(output / Vertex::GameManifest::FileName), report.error))
        {
            return report;
        }

        // ---- Icone do .exe (Windows) ----
        if (!manifest.icon.empty())
        {
            std::string iconError;
            const fs::path icon = IsRegularFile(project / ToPath(manifest.icon)) ? project / ToPath(manifest.icon) : engine / ToPath(manifest.icon);

            if (!SetExecutableIcon(FromPath(exe), FromPath(icon), iconError))
            {
                report.warnings.push_back(iconError);
            }
        }

        // ---- Script do instalador (Inno Setup) ----
        const std::string folderName = FromPath(output.filename());
        const fs::path script = output.parent_path() / ToPath(folderName + "_instalador.iss");
        std::ofstream iss(script, std::ios::binary);

        if (iss)
        {
            // BOM UTF-8: o Inno Setup le acentos do nome do jogo corretamente.
            iss << "\xEF\xBB\xBF" << MakeInstallerScript(manifest, folderName);
            report.installerScript = FromPath(script);
        }
        else
        {
            report.warnings.push_back("nao foi possivel gravar o script do instalador");
        }

        // ---- Tamanho total ----
        for (fs::recursive_directory_iterator it(output, fsError), end; !fsError && it != end; it.increment(fsError))
        {
            if (it->is_regular_file(fsError) && !it->is_symlink(fsError))
            {
                report.totalBytes += static_cast<std::uint64_t>(it->file_size(fsError));
            }
        }

        report.ok = true;
        return report;
    }
}
