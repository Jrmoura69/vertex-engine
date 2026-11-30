#pragma once

// Comandos do Vertex Editor: cada acao (Salvar, Duplicar, Play...) e um
// comando com nome, lugar no menu e atalho. Menus, barra de ferramentas e
// atalhos usam a mesma lista, e o usuario pode trocar os atalhos
// (Preferencias > Atalhos). Sem Dear ImGui: as teclas sao nomes ("S", "F5").

#include <functional>
#include <string>
#include <vector>

namespace VertexEditor
{
    struct VxShortcut
    {
        std::string key;        // "S", "F5", "Delete", "[", "-", "Comma", "Space"... ("" = sem atalho)
        bool ctrl = false;
        bool shift = false;
        bool alt = false;

        bool IsEmpty() const { return key.empty(); }
        bool operator==(const VxShortcut& o) const { return key == o.key && ctrl == o.ctrl && shift == o.shift && alt == o.alt; }
        bool operator!=(const VxShortcut& o) const { return !(*this == o); }

        // "Ctrl+Shift+S" <-> atalho. Aceita "Control", "Cmd" e minusculas.
        static bool Parse(const std::string& text, VxShortcut& out);
        std::string ToString() const;

        // Nomes de tecla aceitos (para a tela de atalhos).
        static bool IsKnownKey(const std::string& key);
        static const std::vector<std::string>& KnownKeys();
    };

    struct VxCommand
    {
        std::string id;          // "file.save" (unico; vai para as preferencias)
        std::string label;       // "Salvar"
        std::string menu;        // "Arquivo" ("" = fora dos menus: so atalho/barra)
        std::string group;       // muda de grupo = separador no menu
        int icon = 0;            // Theme::Icon (0 = nenhum)
        VxShortcut defaultShortcut;
        VxShortcut shortcut;     // o atual (padrao ou do usuario)
        std::function<void()> action;
        std::function<bool()> enabled;                 // vazio = sempre
        std::function<bool()> checked;                 // vazio = nao e de marcar
        std::function<std::string()> dynamicLabel;     // "Desfazer Mover" (vazio = label)
        bool repeat = false;     // segurar a tecla repete ([ e ] do pincel)
        bool allowInText = false;// funciona mesmo digitando num campo

        std::string DisplayLabel() const { return dynamicLabel ? dynamicLabel() : label; }
        bool IsEnabled() const { return !enabled || enabled(); }
        bool IsChecked() const { return checked && checked(); }
    };

    class VxCommandRegistry
    {
    public:
        // Registra (ou substitui, se o id ja existe). Devolve o comando guardado.
        VxCommand& Register(VxCommand command);
        bool Remove(const std::string& id);

        VxCommand* Find(const std::string& id);
        const VxCommand* Find(const std::string& id) const;

        // Roda se existir e estiver habilitado. false se nao rodou.
        bool Execute(const std::string& id);

        // Troca o atalho. Se outro comando usava o mesmo atalho, ele fica sem
        // (o id dele volta em `displaced`). Atalho vazio = tira o atalho.
        bool SetShortcut(const std::string& id, const VxShortcut& shortcut, std::string* displaced = nullptr);
        void ResetShortcut(const std::string& id);
        void ResetAllShortcuts();

        // Quem usa este atalho (nullptr = ninguem).
        const VxCommand* FindByShortcut(const VxShortcut& shortcut) const;
        // Pares de comandos com o mesmo atalho (deveria ser vazio).
        std::vector<std::pair<std::string, std::string>> Conflicts() const;

        // Atalhos diferentes do padrao, para salvar ("file.save" -> "Ctrl+S").
        std::vector<std::pair<std::string, std::string>> CustomShortcuts() const;
        // Aplica atalhos salvos (ids desconhecidos ficam guardados para quando
        // o comando for registrado, ex.: o de uma ferramenta). Devolve quantos aplicou.
        int ApplyCustomShortcuts(const std::vector<std::pair<std::string, std::string>>& saved);

        const std::vector<VxCommand>& All() const { return commands; }
        std::vector<const VxCommand*> InMenu(const std::string& menu) const;
        std::vector<std::string> Menus() const;   // na ordem em que apareceram

    private:
        std::vector<VxCommand> commands;
        std::vector<std::pair<std::string, std::string>> pending;   // atalhos salvos de comandos ainda nao registrados
    };
}
