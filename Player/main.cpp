// Vertex_Player: o executavel de um jogo exportado (vira "MeuJogo.exe").
//
// E a engine SEM o editor e sem a demo. Ao abrir, le o game.vgame que
// fica ao lado do executavel (nome, cena inicial, resolucao, tela cheia,
// icone) e abre a cena inicial. Os scripts Lua fazem o resto.
//
// Opcoes (para testar):
//   --game <pasta>       usa o jogo de outra pasta
//   --windowed           ignora a tela cheia
//   --noaudio            sem som
//   --frames N --screenshot arquivo.png   roda N frames, salva a tela e fecha
//   --vulkan / --gl      forca o backend (sem isso: Vulkan se der, senao OpenGL)

#include "Core/AssetPack.h"
#include "Core/FileSystem.h"
#include "Core/Engine.h"
#include "Core/GameManifest.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // no Windows: programa de janela (sem console preto)

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace
{
    fs::path Utf8Path(const std::string& text)
    {
        return fs::path(std::u8string(text.begin(), text.end()));
    }

    std::string FromPath(const fs::path& path)
    {
        const std::u8string text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    }

    int Fail(const std::string& title, const std::string& message)
    {
        std::cerr << message << "\n";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr);
        return 1;
    }

    // Data.vpak: extrai uma vez para a pasta de dados do usuario. A pasta
    // leva o tamanho e a data do pacote no nome: um jogo atualizado
    // extrai de novo; o mesmo jogo aberto outra vez nao.
    bool PrepareAssetsFromPack(const std::string& gameFolder, const Vertex::GameManifest& manifest, std::string& outRoot, std::string& error)
    {
        const fs::path pack = Utf8Path(gameFolder) / Vertex::GameManifest::PackName;
        std::error_code fsError;

        const auto size = fs::file_size(pack, fsError);

        if (fsError)
        {
            error = "o arquivo " + std::string(Vertex::GameManifest::PackName) + " nao foi encontrado ao lado do jogo";
            return false;
        }

        const auto stamp = static_cast<unsigned long long>(fs::last_write_time(pack, fsError).time_since_epoch().count());

        char* pref = SDL_GetPrefPath("VertexGames", Vertex::GameManifest::SafeFileName(manifest.name).c_str());

        if (!pref)
        {
            error = std::string("sem pasta de dados do usuario: ") + SDL_GetError();
            return false;
        }

        const fs::path cache = Utf8Path(pref) / ("dados_" + std::to_string(size) + "_" + std::to_string(stamp));
        SDL_free(pref);

        const fs::path done = cache / ".extraido";

        if (!fs::exists(done, fsError))
        {
            fs::remove_all(cache, fsError);

            int count = 0;

            if (!Vertex::AssetPack::Extract(FromPath(pack), FromPath(cache), error, &count))
            {
                return false;
            }

            FILE* marker = std::fopen(FromPath(done).c_str(), "wb");

            if (marker)
            {
                std::fclose(marker);
            }

            std::cout << "Pacote extraido: " << count << " arquivos em " << FromPath(cache) << "\n";
        }

        outRoot = FromPath(cache);
        return true;
    }
}

int main(int argc, char* argv[])
{
    std::string gameFolder;
    bool windowed = false;
    bool audio = true;
    int frames = 0;
    std::string screenshot;
    Vertex::RHI::Preference graphics = Vertex::RHI::Preference::Auto;

    for (int i = 1; i < argc; ++i)
    {
        const bool hasValue = i + 1 < argc;

        if (std::strcmp(argv[i], "--game") == 0 && hasValue) gameFolder = argv[++i];
        else if (std::strcmp(argv[i], "--windowed") == 0) windowed = true;
        else if (std::strcmp(argv[i], "--noaudio") == 0) audio = false;
        else if (std::strcmp(argv[i], "--frames") == 0 && hasValue) frames = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--screenshot") == 0 && hasValue) screenshot = argv[++i];
        else if (Vertex::RHI::ParsePreferenceFlag(argv[i], graphics)) {}
    }

    if (gameFolder.empty())
    {
        const char* base = Vertex::FileSystem::BasePath();
        gameFolder = base ? base : ".";
    }

    gameFolder = FromPath(fs::absolute(Utf8Path(gameFolder)).lexically_normal());

    Vertex::GameManifest manifest;
    std::string error;

    if (!manifest.Load(FromPath(Utf8Path(gameFolder) / Vertex::GameManifest::FileName), error))
    {
        return Fail("Vertex Player", "Este jogo esta incompleto: " + error);
    }

    // Pasta de onde saem cenas, scripts, sons... ("Assets/..." relativo a ela).
    std::string assetRoot = gameFolder;

    if (manifest.packed && !PrepareAssetsFromPack(gameFolder, manifest, assetRoot, error))
    {
        return Fail(manifest.name, "Nao foi possivel abrir os arquivos do jogo: " + error);
    }

    std::error_code fsError;
    fs::current_path(Utf8Path(assetRoot), fsError);

    if (fsError)
    {
        return Fail(manifest.name, "Nao foi possivel entrar na pasta do jogo: " + fsError.message());
    }

    EngineConfig config;
    config.playerMode = true;
    config.graphics = graphics;
    config.title = manifest.name;
    config.width = manifest.width;
    config.height = manifest.height;
    config.fullscreen = manifest.fullscreen && !windowed && frames == 0;
    config.vsync = manifest.vsync;
    config.scenePath = manifest.startScene;
    config.iconPath = manifest.icon;
    config.loadingImage = manifest.loadingImage;
    config.audio = audio;
    config.saveSettingsOnExit = false;
    config.exitAfterFrames = frames;
    config.screenshotPath = screenshot;

    Engine engine;

    if (!engine.Initialize(config))
    {
        return 1;
    }

    engine.Run();
    engine.Shutdown();

    return 0;
}
