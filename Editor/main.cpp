// Vertex_Editor: o editor de cenas da Vertex Engine.
//
//   Vertex_Editor                         abre a tela de projetos
//   Vertex_Editor C:/Jogos/MeuJogo        abre o projeto direto
//   Vertex_Editor C:/Jogos/MeuJogo --scene Scenes/fase2.vscene
//
//   Vertex_Editor --tutorial                   (abre o tutorial; --guia Reacoes.md abre outro guia)
//   Vertex_Editor C:/Jogos/MeuJogo --play      (ja abre jogando)
//   Vertex_Editor C:/Jogos/MeuJogo --export C:/Saida/MeuJogo [--pack]   (exporta e fecha)
//
// Opcoes para testes automaticos:
//   --frames N --screenshot arquivo.png --select NomeDoObjeto --focus Assets --assets Assets/Models --size 1600x900 --novsync
//
// Graficos: --vulkan / --gl / --auto (sem isso vale Editar > Preferencias; o padrao e Vulkan se der, senao OpenGL)

#include "EditorApp.h"
#include "Core/Version.h"
#include "Platform/AndroidFiles.h"

#if defined(__ANDROID__)
// Android: o SDL chama SDL_main (de dentro do app Java SDLActivity).
#include <SDL3/SDL_main.h>
#include <android/log.h>
#include <fstream>
#include <streambuf>
#include <vector>

namespace
{
    // std::cout / std::cerr vao para o logcat ("adb logcat -s Vertex").
    class LogcatBuffer : public std::streambuf
    {
    public:
        explicit LogcatBuffer(int priority) : priority(priority) {}

    protected:
        int overflow(int c) override
        {
            if (c == traits_type::eof()) return 0;
            if (c == '\n') { flushLine(); return c; }
            line += static_cast<char>(c);
            return c;
        }

        int sync() override
        {
            flushLine();
            return 0;
        }

    private:
        void flushLine()
        {
            if (line.empty()) return;
            __android_log_write(priority, "Vertex", line.c_str());
            if (Journal().is_open())
            {
                Journal() << line << std::endl;   // grava na hora: sobrevive a uma queda
            }
            line.clear();
        }

    public:
        // Diario da abertura (<memoria do app>/inicio.log): se o app cair
        // antes de abrir, na proxima vez as ultimas linhas aparecem numa
        // mensagem (sem PC nem adb para ver o motivo).
        static std::ofstream& Journal()
        {
            static std::ofstream file;
            return file;
        }

        int priority;
        std::string line;
    };
}
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

int main(int argc, char* argv[])
{
    VertexEditor::EditorApp::Options options;

    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];
        const bool hasValue = i + 1 < argc;

        if (argument == "--scene" && hasValue)
        {
            options.scenePath = argv[++i];
        }
        else if (argument == "--frames" && hasValue)
        {
            options.frames = std::atoi(argv[++i]);
        }
        else if (argument == "--screenshot" && hasValue)
        {
            options.screenshotPath = argv[++i];
        }
        else if (argument == "--assets" && hasValue)
        {
            options.assetFolder = argv[++i];
        }
        else if (argument == "--focus" && hasValue)
        {
            options.focusWindow = argv[++i];
        }
        else if (argument == "--select" && hasValue)
        {
            options.selectName = argv[++i];
        }
        else if (argument == "--size" && hasValue)
        {
            int width = 0;
            int height = 0;

            if (std::sscanf(argv[++i], "%dx%d", &width, &height) == 2 && width > 320 && height > 240)
            {
                options.width = width;
                options.height = height;
            }
        }
        else if (argument == "--export" && hasValue)
        {
            options.exportFolder = argv[++i];
            options.frames = 1;
        }
        else if (argument == "--pack")
        {
            options.exportPack = true;
        }
        else if (argument == "--play")
        {
            options.startPlay = true;
        }
        else if (Vertex::RHI::ParsePreferenceFlag(argv[i], options.graphics))
        {
            options.graphicsForced = true;
        }
        else if (argument == "--selftest")
        {
            options.selfTest = true;
        }
        else if (argument == "--novsync")
        {
            options.vsync = false;
        }
        else if (argument == "--help" || argument == "-h")
        {
            std::cout << "Uso: Vertex_Editor [pasta-do-projeto | Projeto.vproject] [--scene cena.vscene]\n";
            return 0;
        }
        else if (argument == "--toque")
        {
            options.touch = true;
        }
        else if (argument == "--tutorial")
        {
            options.guide = "Tutorial.md";
        }
        else if (argument == "--guia" && hasValue)
        {
            options.guide = argv[++i];
        }
        else if (argument == "--pagina" && hasValue)
        {
            const std::string page = argv[++i];
            options.hubPage = page == "novo" ? 1 : page == "aprender" ? 2 : 0;
        }
        else if (argument == "--version")
        {
            std::cout << "Vertex Editor " << Vertex::EngineVersion << "\n";
            return 0;
        }
        else if (!argument.empty() && argument[0] != '-')
        {
            options.projectPath = argument;
        }
        else
        {
            std::cerr << "Opcao desconhecida: " << argument << "\n";
        }
    }

#if defined(__ANDROID__)
    static LogcatBuffer logOut(ANDROID_LOG_INFO);
    static LogcatBuffer logErr(ANDROID_LOG_WARN);
    std::cout.rdbuf(&logOut);
    std::cerr.rdbuf(&logErr);

    const std::string journalPath = std::string(SDL_GetAndroidInternalStoragePath() ? SDL_GetAndroidInternalStoragePath() : ".") + "/inicio.log";
    {
        // A abertura anterior caiu antes de terminar? Mostra o que ela disse.
        std::ifstream previous(journalPath);
        std::vector<std::string> lines;
        bool started = false;
        for (std::string l; std::getline(previous, l);)
        {
            if (l.rfind("### iniciado", 0) == 0) started = true;
            lines.push_back(l);
        }
        if (!lines.empty() && !started)
        {
            std::string text = "Na ultima vez o Vertex Editor fechou antes de abrir. As ultimas mensagens foram:\n\n";
            for (size_t i = lines.size() > 25 ? lines.size() - 25 : 0; i < lines.size(); ++i) text += lines[i] + "\n";
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Vertex Editor", text.c_str(), nullptr);
        }
    }
    LogcatBuffer::Journal().open(journalPath, std::ios::trunc);
    std::cout << "Vertex Editor " << Vertex::EngineVersion << " (Android) abrindo\n";
#endif

#if defined(__ANDROID__)
    // Celular deitado (as duas direcoes), e o botao "voltar" fica com o
    // editor (fecha menus, para o Play) em vez de fechar o app.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
#endif

    // Android: copia Shaders/Assets/docs de dentro do APK na primeira vez.
    std::string filesError;
    if (!Vertex::Android::PrepareEngineFiles(filesError))
    {
        std::cerr << "Erro ao preparar os arquivos da engine: " << filesError << "\n";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Vertex Editor", ("Erro ao preparar os arquivos da engine:\n" + filesError).c_str(), nullptr);
        return 1;
    }

    VertexEditor::EditorApp editor;

    if (!editor.Initialize(options))
    {
#if defined(__ANDROID__)
        // Sem console no celular: mostra as ultimas mensagens na tela.
        LogcatBuffer::Journal().flush();
        std::ifstream journal(journalPath);
        std::vector<std::string> lines;
        for (std::string l; std::getline(journal, l);) lines.push_back(l);
        std::string text = "O Vertex Editor nao conseguiu abrir:\n\n";
        for (size_t i = lines.size() > 20 ? lines.size() - 20 : 0; i < lines.size(); ++i) text += lines[i] + "\n";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Vertex Editor", text.c_str(), nullptr);
        std::cout << "### iniciado (com erro, ja mostrado)\n";
#endif
        editor.Shutdown();
        return 1;
    }

#if defined(__ANDROID__)
    std::cout << "### iniciado\n";
#endif

    editor.Run();

    const int failures = editor.GetSelfTestFailures();
    const int exitCode = editor.GetExitCode();
    editor.Shutdown();

    return failures != 0 ? 2 : exitCode;
}
