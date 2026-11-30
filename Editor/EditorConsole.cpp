#include "EditorConsole.h"

#include <SDL3/SDL.h>

#include <iostream>
#include <streambuf>

namespace VertexEditor
{
    /*
        streambuf que repassa tudo para o original (terminal) e, a cada
        fim de linha, guarda a linha no console.
    */
    class EditorConsole::Capture final : public std::streambuf
    {
    public:
        Capture(EditorConsole& owner, std::ostream& stream, bool errorStream)
            : console(owner),
              target(stream),
              original(stream.rdbuf()),
              isError(errorStream)
        {
            target.rdbuf(this);
        }

        ~Capture() override
        {
            Flush();
            target.rdbuf(original);
        }

    protected:
        int_type overflow(int_type ch) override
        {
            if (ch == traits_type::eof())
            {
                return traits_type::not_eof(ch);
            }

            const char c = static_cast<char>(ch);

            if (original)
            {
                original->sputc(c);
            }

            Append(&c, 1);
            return ch;
        }

        std::streamsize xsputn(const char* text, std::streamsize count) override
        {
            if (original)
            {
                original->sputn(text, count);
            }

            Append(text, static_cast<size_t>(count));
            return count;
        }

        int sync() override
        {
            return original ? original->pubsync() : 0;
        }

    private:
        void Append(const char* text, size_t count)
        {
            std::lock_guard<std::mutex> lock(lineMutex);

            for (size_t i = 0; i < count; ++i)
            {
                if (text[i] == '\n')
                {
                    FlushLocked();
                }
                else if (text[i] != '\r')
                {
                    line += text[i];
                }
            }
        }

        void Flush()
        {
            std::lock_guard<std::mutex> lock(lineMutex);
            FlushLocked();
        }

        void FlushLocked()
        {
            if (!line.empty())
            {
                console.Add(EditorConsole::Classify(line, isError), line);
                line.clear();
            }
        }

        EditorConsole& console;
        std::ostream& target;
        std::streambuf* original;
        bool isError;
        std::string line;
        std::mutex lineMutex;
    };

    namespace
    {
        void SDLCALL LogToConsole(void*, int, SDL_LogPriority priority, const char* message)
        {
            if (!message)
            {
                return;
            }

            EditorConsole::Level level = EditorConsole::Level::Info;

            if (priority >= SDL_LOG_PRIORITY_ERROR)
            {
                level = EditorConsole::Level::Error;
            }
            else if (priority == SDL_LOG_PRIORITY_WARN)
            {
                level = EditorConsole::Level::Warning;
            }

            EditorConsole::Get().Add(level, std::string("SDL: ") + message);
        }
    }

    EditorConsole& EditorConsole::Get()
    {
        static EditorConsole instance;
        return instance;
    }

    EditorConsole::EditorConsole() = default;

    EditorConsole::~EditorConsole()
    {
        Uninstall();
    }

    void EditorConsole::Install()
    {
        if (installed)
        {
            return;
        }

        coutCapture = std::make_unique<Capture>(*this, std::cout, false);
        cerrCapture = std::make_unique<Capture>(*this, std::cerr, true);

        SDL_SetLogOutputFunction(LogToConsole, nullptr);

        installed = true;
    }

    void EditorConsole::Uninstall()
    {
        if (!installed)
        {
            return;
        }

        SDL_SetLogOutputFunction(SDL_GetDefaultLogOutputFunction(), nullptr);

        coutCapture.reset();
        cerrCapture.reset();

        installed = false;
    }

    EditorConsole::Level EditorConsole::Classify(const std::string& text, bool fromErrorStream)
    {
        const bool looksLikeWarning =
            text.find("Aviso") != std::string::npos ||
            text.find("aviso") != std::string::npos ||
            text.find("Warning") != std::string::npos;

        if (looksLikeWarning)
        {
            return Level::Warning;
        }

        return fromErrorStream ? Level::Error : Level::Info;
    }

    void EditorConsole::Add(Level level, const std::string& text)
    {
        std::lock_guard<std::mutex> lock(mutex);

        ++counts[static_cast<int>(level)];
        ++version;

        if (!entries.empty() && entries.back().level == level && entries.back().text == text)
        {
            ++entries.back().count;
            return;
        }

        Entry entry;
        entry.level = level;
        entry.text = text;
        entry.time = static_cast<double>(SDL_GetTicks()) / 1000.0;

        entries.push_back(std::move(entry));

        // Limite para nao crescer sem fim.
        constexpr size_t MaxEntries = 2000;

        if (entries.size() > MaxEntries)
        {
            entries.erase(entries.begin(), entries.begin() + static_cast<long>(entries.size() - MaxEntries));
        }
    }

    void EditorConsole::Clear()
    {
        std::lock_guard<std::mutex> lock(mutex);

        entries.clear();
        counts[0] = counts[1] = counts[2] = 0;
        ++version;
    }

    std::vector<EditorConsole::Entry> EditorConsole::GetEntries() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return entries;
    }

    bool EditorConsole::GetLast(Entry& out) const
    {
        std::lock_guard<std::mutex> lock(mutex);

        if (entries.empty())
        {
            return false;
        }

        out = entries.back();
        return true;
    }

    int EditorConsole::GetCount(Level level) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return counts[static_cast<int>(level)];
    }

    unsigned long long EditorConsole::GetVersion() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return version;
    }
}
