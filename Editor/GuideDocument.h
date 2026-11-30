#pragma once

#include <string>
#include <vector>

namespace VertexEditor
{
    /*
        Guias e tutoriais dentro do editor (painel "Aprender").

        Os guias sao os proprios arquivos de docs/ (Markdown). Este arquivo
        so le o texto e separa em blocos; quem desenha e o EditorGuide.cpp.
        Sem ImGui, para ser testado (cenario 51) e reaproveitado na versao
        de celular, onde nao ha navegador de arquivos nem leitor de .md.

        Markdown aceito (o que os docs usam):
          # / ## / ###        titulos
          - item / 1. item    listas
          ```                 bloco de codigo
          | a | b |           tabelas
          > texto             destaque
          ![legenda](img.png) imagem (relativa ao .md)
          **negrito**, `codigo`, [texto](Outro.md)  dentro do texto
    */
    struct GuideLink
    {
        std::string text;
        std::string target;      // "Reacoes.md", "https://..."
    };

    struct GuideBlock
    {
        enum class Kind { Heading, Paragraph, Bullet, Numbered, Code, Table, Quote, Image, Rule };

        Kind kind = Kind::Paragraph;
        int level = 0;                                   // titulo: 1..3; lista numerada: o numero
        std::string text;                                // ja sem os marcadores de **, ` e [..](..)
        std::string language;                            // bloco de codigo: "lua", "sh"...
        std::vector<std::vector<std::string>> rows;      // tabela: linha 0 = cabecalho
        std::vector<GuideLink> links;                    // links citados no texto
        std::string image;                               // imagem: caminho relativo ao .md
    };

    struct GuideDocument
    {
        std::string title;                               // primeiro titulo
        std::vector<GuideBlock> blocks;

        static GuideDocument Parse(const std::string& markdown);

        // Texto sem **, __, `, e [texto](link) -> texto. Os links vao para links.
        static std::string StripInline(const std::string& text, std::vector<GuideLink>* links = nullptr);

        // Titulos (para o indice do guia).
        std::vector<int> Headings() const;
    };

    // Guias que aparecem em "Aprender" (Hub e menu Ajuda).
    struct GuideEntry
    {
        const char* title;
        const char* description;
        const char* file;          // em docs/
        const char* group;         // "Comecar", "Sem programar", "Programar", "Mundo", "Projeto"
    };

    const std::vector<GuideEntry>& Guides();
}
