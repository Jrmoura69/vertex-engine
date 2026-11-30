#include "VxCommands.h"

#include <algorithm>
#include <cctype>

namespace VertexEditor
{
    namespace
    {
        std::string Lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        std::string Trim(const std::string& text)
        {
            size_t a = 0;
            size_t b = text.size();
            while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
            while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
            return text.substr(a, b - a);
        }
    }

    const std::vector<std::string>& VxShortcut::KnownKeys()
    {
        static const std::vector<std::string> keys = []()
        {
            std::vector<std::string> list;
            for (char c = 'A'; c <= 'Z'; ++c) list.emplace_back(1, c);
            for (char c = '0'; c <= '9'; ++c) list.emplace_back(1, c);
            for (int i = 1; i <= 12; ++i) list.push_back("F" + std::to_string(i));
            const char* named[] = { "Delete", "Backspace", "Escape", "Enter", "Space", "Tab", "Insert", "Home", "End",
                                    "PageUp", "PageDown", "Up", "Down", "Left", "Right", "[", "]", "-", "=", "Comma",
                                    "Period", "Slash", ";", "'", "`" };
            for (const char* name : named) list.emplace_back(name);
            return list;
        }();

        return keys;
    }

    bool VxShortcut::IsKnownKey(const std::string& key)
    {
        const auto& keys = KnownKeys();
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }

    bool VxShortcut::Parse(const std::string& raw, VxShortcut& out)
    {
        VxShortcut result;
        const std::string text = Trim(raw);

        if (text.empty())
        {
            out = result;
            return true;   // sem atalho
        }

        // Separa por '+', mas "Ctrl++" ou "+" sozinho nao existem: a tecla "=" cobre.
        std::vector<std::string> parts;
        std::string current;

        for (char c : text)
        {
            if (c == '+' && !current.empty())
            {
                parts.push_back(Trim(current));
                current.clear();
            }
            else
            {
                current += c;
            }
        }

        parts.push_back(Trim(current));

        for (size_t i = 0; i < parts.size(); ++i)
        {
            const std::string part = parts[i];
            const std::string lower = Lower(part);
            const bool last = i + 1 == parts.size();

            if (!last)
            {
                if (lower == "ctrl" || lower == "control" || lower == "cmd") result.ctrl = true;
                else if (lower == "shift") result.shift = true;
                else if (lower == "alt" || lower == "option") result.alt = true;
                else return false;
                continue;
            }

            // A tecla: normaliza maiusculas ("s" -> "S", "f5" -> "F5", "delete" -> "Delete").
            std::string key;

            for (const std::string& known : KnownKeys())
            {
                if (Lower(known) == lower)
                {
                    key = known;
                    break;
                }
            }

            if (lower == "del") key = "Delete";
            if (lower == "esc") key = "Escape";
            if (lower == "return") key = "Enter";
            if (lower == ",") key = "Comma";
            if (lower == ".") key = "Period";
            if (lower == "/") key = "Slash";
            if (lower == "minus") key = "-";

            if (key.empty())
            {
                return false;
            }

            result.key = key;
        }

        out = result;
        return true;
    }

    std::string VxShortcut::ToString() const
    {
        if (key.empty())
        {
            return std::string();
        }

        std::string text;
        if (ctrl) text += "Ctrl+";
        if (shift) text += "Shift+";
        if (alt) text += "Alt+";

        if (key == "Comma") text += ",";
        else if (key == "Period") text += ".";
        else if (key == "Slash") text += "/";
        else text += key;

        return text;
    }

    VxCommand& VxCommandRegistry::Register(VxCommand command)
    {
        if (command.shortcut.IsEmpty())
        {
            command.shortcut = command.defaultShortcut;
        }

        // Atalho salvo pelo usuario antes do comando existir.
        for (auto it = pending.begin(); it != pending.end(); ++it)
        {
            VxShortcut saved;

            if (it->first == command.id && VxShortcut::Parse(it->second, saved))
            {
                command.shortcut = saved;
                pending.erase(it);
                break;
            }
        }

        for (VxCommand& existing : commands)
        {
            if (existing.id == command.id)
            {
                existing = std::move(command);
                return existing;
            }
        }

        commands.push_back(std::move(command));
        return commands.back();
    }

    bool VxCommandRegistry::Remove(const std::string& id)
    {
        const auto it = std::find_if(commands.begin(), commands.end(), [&id](const VxCommand& c) { return c.id == id; });

        if (it == commands.end())
        {
            return false;
        }

        commands.erase(it);
        return true;
    }

    VxCommand* VxCommandRegistry::Find(const std::string& id)
    {
        for (VxCommand& command : commands)
        {
            if (command.id == id) return &command;
        }

        return nullptr;
    }

    const VxCommand* VxCommandRegistry::Find(const std::string& id) const
    {
        return const_cast<VxCommandRegistry*>(this)->Find(id);
    }

    bool VxCommandRegistry::Execute(const std::string& id)
    {
        VxCommand* command = Find(id);

        if (!command || !command->action || !command->IsEnabled())
        {
            return false;
        }

        // Copia: a acao pode registrar/remover comandos.
        const std::function<void()> action = command->action;
        action();
        return true;
    }

    bool VxCommandRegistry::SetShortcut(const std::string& id, const VxShortcut& shortcut, std::string* displaced)
    {
        VxCommand* command = Find(id);

        if (!command || (!shortcut.IsEmpty() && !VxShortcut::IsKnownKey(shortcut.key)))
        {
            return false;
        }

        if (displaced) displaced->clear();

        if (!shortcut.IsEmpty())
        {
            for (VxCommand& other : commands)
            {
                if (other.id != id && other.shortcut == shortcut)
                {
                    other.shortcut = VxShortcut();
                    if (displaced) *displaced = other.id;
                }
            }
        }

        command->shortcut = shortcut;
        return true;
    }

    void VxCommandRegistry::ResetShortcut(const std::string& id)
    {
        if (VxCommand* command = Find(id))
        {
            SetShortcut(id, command->defaultShortcut);
        }
    }

    void VxCommandRegistry::ResetAllShortcuts()
    {
        for (VxCommand& command : commands)
        {
            command.shortcut = command.defaultShortcut;
        }
    }

    const VxCommand* VxCommandRegistry::FindByShortcut(const VxShortcut& shortcut) const
    {
        if (shortcut.IsEmpty())
        {
            return nullptr;
        }

        for (const VxCommand& command : commands)
        {
            if (command.shortcut == shortcut) return &command;
        }

        return nullptr;
    }

    std::vector<std::pair<std::string, std::string>> VxCommandRegistry::Conflicts() const
    {
        std::vector<std::pair<std::string, std::string>> conflicts;

        for (size_t i = 0; i < commands.size(); ++i)
        {
            for (size_t j = i + 1; j < commands.size(); ++j)
            {
                if (!commands[i].shortcut.IsEmpty() && commands[i].shortcut == commands[j].shortcut)
                {
                    conflicts.emplace_back(commands[i].id, commands[j].id);
                }
            }
        }

        return conflicts;
    }

    std::vector<std::pair<std::string, std::string>> VxCommandRegistry::CustomShortcuts() const
    {
        std::vector<std::pair<std::string, std::string>> custom;

        for (const VxCommand& command : commands)
        {
            if (command.shortcut != command.defaultShortcut)
            {
                custom.emplace_back(command.id, command.shortcut.ToString());   // "" = o usuario tirou o atalho
            }
        }

        // Os que ainda nao foram registrados continuam salvos.
        custom.insert(custom.end(), pending.begin(), pending.end());
        return custom;
    }

    int VxCommandRegistry::ApplyCustomShortcuts(const std::vector<std::pair<std::string, std::string>>& saved)
    {
        int applied = 0;

        for (const auto& entry : saved)
        {
            VxShortcut shortcut;

            if (!VxShortcut::Parse(entry.second, shortcut))
            {
                continue;
            }

            if (Find(entry.first))
            {
                if (SetShortcut(entry.first, shortcut)) ++applied;
            }
            else
            {
                pending.push_back(entry);
            }
        }

        return applied;
    }

    std::vector<const VxCommand*> VxCommandRegistry::InMenu(const std::string& menu) const
    {
        std::vector<const VxCommand*> list;

        for (const VxCommand& command : commands)
        {
            if (command.menu == menu) list.push_back(&command);
        }

        return list;
    }

    std::vector<std::string> VxCommandRegistry::Menus() const
    {
        std::vector<std::string> menus;

        for (const VxCommand& command : commands)
        {
            if (!command.menu.empty() && std::find(menus.begin(), menus.end(), command.menu) == menus.end())
            {
                menus.push_back(command.menu);
            }
        }

        return menus;
    }
}
