#pragma once

// Arranjos de paineis salvos com nome (Janela > Arranjos). O conteudo e o
// texto que o Dear ImGui gera para o docking; aqui so se guarda em arquivo.

#include <string>
#include <vector>

namespace VertexEditor
{
    class VxLayoutStore
    {
    public:
        // Pasta onde ficam os arranjos (<preferencias>/layouts). Cria se nao existir.
        void SetFolder(const std::string& folder);
        const std::string& GetFolder() const { return folder; }

        // Nome vira arquivo seguro ("Meu arranjo!" -> "Meu arranjo.vlayout").
        static std::string SanitizeName(const std::string& name);

        bool Save(const std::string& name, const std::string& content, std::string* error = nullptr);
        bool Load(const std::string& name, std::string& content) const;
        bool Remove(const std::string& name);
        bool Exists(const std::string& name) const;
        std::vector<std::string> List() const;   // nomes, em ordem alfabetica

    private:
        std::string PathFor(const std::string& name) const;
        std::string folder;
    };
}
