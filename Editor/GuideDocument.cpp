#include "GuideDocument.h"

#include <cctype>
#include <sstream>

namespace VertexEditor
{
    namespace
    {
        std::string Trim(const std::string& text)
        {
            size_t begin = 0;
            size_t end = text.size();
            while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r')) ++begin;
            while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) --end;
            return text.substr(begin, end - begin);
        }

        bool StartsWith(const std::string& text, const char* prefix)
        {
            return text.rfind(prefix, 0) == 0;
        }

        // "| a | b |" -> {"a", "b"}
        std::vector<std::string> SplitRow(const std::string& line)
        {
            std::vector<std::string> cells;
            std::string cell;
            std::string body = Trim(line);
            if (!body.empty() && body.front() == '|') body.erase(body.begin());
            if (!body.empty() && body.back() == '|') body.pop_back();

            bool code = false;
            for (size_t i = 0; i < body.size(); ++i)
            {
                const char c = body[i];
                if (c == '`') code = !code;
                if (c == '\\' && i + 1 < body.size() && body[i + 1] == '|') { cell += '|'; ++i; continue; }
                if (c == '|' && !code) { cells.push_back(Trim(cell)); cell.clear(); continue; }
                cell += c;
            }
            cells.push_back(Trim(cell));
            return cells;
        }

        bool IsSeparatorRow(const std::string& line)
        {
            bool dash = false;
            for (char c : line)
            {
                if (c == '-') dash = true;
                else if (c != '|' && c != ':' && c != ' ' && c != '\t' && c != '\r') return false;
            }
            return dash;
        }

        // "1. texto" -> 1 (0 = nao e item numerado)
        int NumberedItem(const std::string& line, size_t& textStart)
        {
            size_t i = 0;
            int number = 0;
            while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i])))
            {
                number = number * 10 + (line[i] - '0');
                ++i;
            }
            if (i == 0 || i + 1 >= line.size() || line[i] != '.' || line[i + 1] != ' ') return 0;
            textStart = i + 2;
            return number;
        }
    }

    std::string GuideDocument::StripInline(const std::string& text, std::vector<GuideLink>* links)
    {
        std::string out;
        out.reserve(text.size());

        for (size_t i = 0; i < text.size(); ++i)
        {
            const char c = text[i];

            // `codigo`: mantem o conteudo como esta.
            if (c == '`')
            {
                const size_t end = text.find('`', i + 1);
                if (end != std::string::npos)
                {
                    out += text.substr(i + 1, end - i - 1);
                    i = end;
                    continue;
                }
            }

            // **negrito** / __negrito__
            if ((c == '*' || c == '_') && i + 1 < text.size() && text[i + 1] == c)
            {
                ++i;
                continue;
            }

            // *italico* (so quando abre e fecha na mesma linha, sem espaco logo depois)
            if (c == '*' && i + 1 < text.size() && text[i + 1] != ' ')
            {
                const size_t end = text.find('*', i + 1);
                if (end != std::string::npos)
                {
                    out += StripInline(text.substr(i + 1, end - i - 1), links);
                    i = end;
                    continue;
                }
            }

            // [texto](destino)
            if (c == '[')
            {
                const size_t close = text.find(']', i + 1);
                if (close != std::string::npos && close + 1 < text.size() && text[close + 1] == '(')
                {
                    const size_t end = text.find(')', close + 2);
                    if (end != std::string::npos)
                    {
                        const std::string label = StripInline(text.substr(i + 1, close - i - 1), nullptr);
                        if (links) links->push_back({ label, text.substr(close + 2, end - close - 2) });
                        out += label;
                        i = end;
                        continue;
                    }
                }
            }

            out += c;
        }

        return out;
    }

    GuideDocument GuideDocument::Parse(const std::string& markdown)
    {
        GuideDocument doc;
        std::istringstream stream(markdown);
        std::string line;
        std::string paragraph;
        bool inCode = false;
        GuideBlock code;

        auto flushParagraph = [&]()
        {
            const std::string body = Trim(paragraph);
            paragraph.clear();
            if (body.empty()) return;
            GuideBlock block;
            block.kind = GuideBlock::Kind::Paragraph;
            block.text = StripInline(body, &block.links);
            doc.blocks.push_back(block);
        };

        std::vector<std::string> lines;
        while (std::getline(stream, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }

        for (size_t n = 0; n < lines.size(); ++n)
        {
            line = lines[n];
            const std::string trimmed = Trim(line);

            if (inCode)
            {
                if (StartsWith(trimmed, "```"))
                {
                    if (!code.text.empty() && code.text.back() == '\n') code.text.pop_back();
                    doc.blocks.push_back(code);
                    inCode = false;
                }
                else
                {
                    code.text += line + "\n";
                }
                continue;
            }

            if (StartsWith(trimmed, "```"))
            {
                flushParagraph();
                code = GuideBlock();
                code.kind = GuideBlock::Kind::Code;
                code.language = Trim(trimmed.substr(3));
                inCode = true;
                continue;
            }

            if (trimmed.empty())
            {
                flushParagraph();
                continue;
            }

            // Titulos
            if (trimmed[0] == '#')
            {
                size_t level = 0;
                while (level < trimmed.size() && trimmed[level] == '#') ++level;
                if (level <= 6 && level < trimmed.size() && trimmed[level] == ' ')
                {
                    flushParagraph();
                    GuideBlock block;
                    block.kind = GuideBlock::Kind::Heading;
                    block.level = static_cast<int>(level > 3 ? 3 : level);
                    block.text = StripInline(Trim(trimmed.substr(level + 1)), &block.links);
                    if (doc.title.empty()) doc.title = block.text;
                    doc.blocks.push_back(block);
                    continue;
                }
            }

            // Linha horizontal
            if (trimmed == "---" || trimmed == "***" || trimmed == "___")
            {
                flushParagraph();
                GuideBlock block;
                block.kind = GuideBlock::Kind::Rule;
                doc.blocks.push_back(block);
                continue;
            }

            // Imagem sozinha na linha
            if (StartsWith(trimmed, "!["))
            {
                const size_t close = trimmed.find("](");
                const size_t end = trimmed.rfind(')');
                if (close != std::string::npos && end != std::string::npos && end > close)
                {
                    flushParagraph();
                    GuideBlock block;
                    block.kind = GuideBlock::Kind::Image;
                    block.text = trimmed.substr(2, close - 2);
                    block.image = trimmed.substr(close + 2, end - close - 2);
                    doc.blocks.push_back(block);
                    continue;
                }
            }

            // Tabela: linha com | seguida da linha de tracos
            if (trimmed[0] == '|' && n + 1 < lines.size() && IsSeparatorRow(Trim(lines[n + 1])))
            {
                flushParagraph();
                GuideBlock block;
                block.kind = GuideBlock::Kind::Table;
                std::vector<std::string> header = SplitRow(trimmed);
                for (std::string& cell : header) cell = StripInline(cell, &block.links);
                block.rows.push_back(header);
                n += 1;
                while (n + 1 < lines.size() && !Trim(lines[n + 1]).empty() && Trim(lines[n + 1])[0] == '|')
                {
                    ++n;
                    std::vector<std::string> row = SplitRow(lines[n]);
                    for (std::string& cell : row) cell = StripInline(cell, &block.links);
                    row.resize(header.size());
                    block.rows.push_back(row);
                }
                doc.blocks.push_back(block);
                continue;
            }

            // Destaque
            if (trimmed[0] == '>')
            {
                flushParagraph();
                GuideBlock block;
                block.kind = GuideBlock::Kind::Quote;
                block.text = StripInline(Trim(trimmed.substr(1)), &block.links);
                doc.blocks.push_back(block);
                continue;
            }

            // Listas (um item pode continuar nas linhas de baixo, com recuo)
            size_t textStart = 0;
            const int number = NumberedItem(trimmed, textStart);
            const bool bullet = (StartsWith(trimmed, "- ") || StartsWith(trimmed, "* ") || StartsWith(trimmed, "+ "));

            if (bullet || number > 0)
            {
                flushParagraph();
                std::string body = trimmed.substr(bullet ? 2 : textStart);
                while (n + 1 < lines.size() && !Trim(lines[n + 1]).empty() && (lines[n + 1][0] == ' ' || lines[n + 1][0] == '\t'))
                {
                    const std::string next = Trim(lines[n + 1]);
                    size_t s = 0;
                    if (StartsWith(next, "- ") || StartsWith(next, "* ") || NumberedItem(next, s) > 0 || StartsWith(next, "```")) break;
                    body += " " + next;
                    ++n;
                }
                GuideBlock block;
                block.kind = bullet ? GuideBlock::Kind::Bullet : GuideBlock::Kind::Numbered;
                block.level = number;
                block.text = StripInline(body, &block.links);
                doc.blocks.push_back(block);
                continue;
            }

            paragraph += (paragraph.empty() ? "" : " ") + trimmed;
        }

        flushParagraph();

        if (inCode)   // bloco de codigo sem fechar: mostra assim mesmo
        {
            doc.blocks.push_back(code);
        }

        return doc;
    }

    std::vector<int> GuideDocument::Headings() const
    {
        std::vector<int> result;
        for (int i = 0; i < static_cast<int>(blocks.size()); ++i)
        {
            if (blocks[static_cast<size_t>(i)].kind == GuideBlock::Kind::Heading) result.push_back(i);
        }
        return result;
    }

    const std::vector<GuideEntry>& Guides()
    {
        static const std::vector<GuideEntry> guides = {
            { "Seu primeiro jogo", "Do projeto vazio ao jogo exportado: fase, física, script do jogador, moedas, som, menu e save.", "Tutorial.md", "Começar" },
            { "Editor no celular (toque)", "Gestos na cena, interface maior e o arranjo de celular; e o plano da versão mobile.", "Mobile.md", "Começar" },
            { "Smart Setup", "Escolha um perfil (Personagem Jogável, Inimigo, Veículo, Porta...) e o modelo fica pronto para jogar.", "SmartSetup.md", "Começar" },
            { "Reações", "\"Quando isto acontecer, faça aquilo\" no próprio objeto, sem arquivo e sem programar.", "Reacoes.md", "Sem programar" },
            { "Mecânicas prontas", "Gameplay Composer: porta com chave, coletável, inimigo, conexões entre objetos.", "GameplayComposer.md", "Sem programar" },
            { "Script visual (blocos)", "Eventos, ações e valores ligados por fios; vira Lua por trás.", "ScriptVisual.md", "Sem programar" },
            { "Telas de UI", "Menus e HUD arrastando elementos, com âncoras para qualquer resolução.", "TelasUI.md", "Sem programar" },
            { "Linha do Tempo", "Animações e cutscenes com quadros-chave, curvas e eventos.", "LinhaDoTempo.md", "Sem programar" },
            { "Scripts Lua", "Todos os comandos de script, com exemplos.", "ScriptsLua.md", "Programar" },
            { "Movimento suave", "Ir de um valor a outro com uma curva, em uma linha de Lua.", "MovimentoSuave.md", "Programar" },
            { "Personagem e animação", "Animação escolhida pelo corpo, IK dos pés, cabeça olhando, mãos.", "Movimento.md", "Programar" },
            { "Vida, percepção e navegação", "Dano, times, cone de visão e inimigos que contornam paredes.", "VidaNavegacao.md", "Programar" },
            { "Prefabs", "Objetos prontos com cópias ligadas que acompanham as mudanças.", "Prefabs.md", "Mundo" },
            { "Luz, céu e LOD", "Céu físico pela hora do dia, luz indireta, SSAO e níveis de detalhe.", "Iluminacao.md", "Mundo" },
            { "Jogo de corrida", "Como o exemplo de corrida foi montado: pista, carro, rivais e voltas.", "Corrida.md", "Mundo" },
            { "Arquivos e recuperação", "Versão dos arquivos, conversão automática e salvamento automático.", "Arquivos.md", "Projeto" },
            { "Builds e instalador", "Pacotes para Windows e Linux e a compilação automática no GitHub.", "Pacotes.md", "Projeto" },
            { "Ambiente Android", "Instalar SDK, NDK e Java com um script e gerar o APK de teste (Java + C++).", "Android.md", "Projeto" },
            { "Desempenho", "Frustum culling, malhas divididas e o perfilador.", "Desempenho.md", "Projeto" },
            { "Perfilador", "Quanto cada parte da engine gasta por quadro.", "Perfilador.md", "Projeto" },
            { "O editor por dentro", "A camada de interface do Vertex Editor: componentes, comandos, temas.", "VertexEditor.md", "Projeto" },
        };
        return guides;
    }
}
