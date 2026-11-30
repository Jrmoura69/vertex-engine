#pragma once

#include <iosfwd>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace VertexEditor
{
    /*
        Mensagens do motor dentro do editor.

        Captura tudo o que a engine ja escreve em std::cout (informacao)
        e std::cerr (avisos e erros), alem dos logs do SDL. As mensagens
        continuam saindo no terminal tambem.
    */
    class EditorConsole
    {
    public:
        enum class Level
        {
            Info,
            Warning,
            Error
        };

        struct Entry
        {
            Level level = Level::Info;
            std::string text;
            int count = 1;       // mensagens iguais seguidas viram uma so
            double time = 0.0;   // segundos desde que o editor abriu
        };

        static EditorConsole& Get();

        // Passa a capturar std::cout, std::cerr e o SDL_Log.
        void Install();
        void Uninstall();

        void Add(Level level, const std::string& text);
        void Clear();

        // Copia das mensagens (seguro chamar de qualquer thread).
        std::vector<Entry> GetEntries() const;

        // Ultima mensagem (barra de status); false se nao ha nenhuma.
        bool GetLast(Entry& out) const;

        int GetCount(Level level) const;

        // Muda a cada mensagem nova (para rolar o painel ate o fim).
        unsigned long long GetVersion() const;

        // "Aviso: ..." no cerr vira aviso; o resto do cerr vira erro.
        static Level Classify(const std::string& text, bool fromErrorStream);

    private:
        EditorConsole();
        ~EditorConsole();

        class Capture;

        mutable std::mutex mutex;
        std::vector<Entry> entries;
        int counts[3] = { 0, 0, 0 };
        unsigned long long version = 0;

        std::unique_ptr<Capture> coutCapture;
        std::unique_ptr<Capture> cerrCapture;
        bool installed = false;
    };
}
