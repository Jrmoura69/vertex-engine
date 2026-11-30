#pragma once

#include "../Math/Vector3.h"

#include <map>
#include <string>
#include <variant>
#include <vector>

namespace Vertex
{
    /*
        ================================================================
        Mecanicas (Vertex Gameplay Composer)
        ================================================================

        Uma mecanica e um pedaco de jogabilidade pronto (Porta, Coletavel,
        Inventario...) que se coloca num objeto e se configura no
        inspetor, sem programar. Por tras e um script Lua da biblioteca
        (pasta Assets/Mechanics) que pode ser aberto e personalizado.

        Um objeto pode ter varias mecanicas (ex.: Interagivel + Porta).
        Cada uma tem os proprios parametros e conexoes:

            "Quando <evento> acontecer -> <acao> em <objeto>"

            porta.mechanics.push_back(Mechanic::Make("Porta", "Assets/Mechanics/Porta.lua"));
            porta.mechanics[0].params["chave"] = std::string("Chave Vermelha");
            porta.mechanics[0].connections.push_back({ "Abriu", "Luz", "Ativar Objeto", "Ligar", "" });

        Quem roda as mecanicas e o ScriptSystem (junto com os scripts).
    */

    using MechanicValue = std::variant<bool, float, std::string, Vector3>;

    struct MechanicConnection
    {
        std::string event;       // evento desta mecanica ("Abriu")
        std::string target;      // nome do objeto alvo ("" = o proprio objeto)
        std::string mechanic;    // mecanica do alvo que recebe ("" = todas; "Script" = o script do objeto)
        std::string action;      // acao chamada no alvo ("Ligar")
        std::string argument;    // texto opcional passado para a acao

        bool operator==(const MechanicConnection& other) const
        {
            return event == other.event && target == other.target && mechanic == other.mechanic && action == other.action &&
                   argument == other.argument;
        }
    };

    struct Mechanic
    {
        std::string type;                               // nome na biblioteca ("Porta")
        std::string script;                             // arquivo Lua ("Assets/Mechanics/Porta.lua")
        bool enabled = true;
        std::map<std::string, MechanicValue> params;    // so os valores mudados no inspetor
        std::vector<MechanicConnection> connections;

        static Mechanic Make(const std::string& type, const std::string& script)
        {
            Mechanic mechanic;
            mechanic.type = type;
            mechanic.script = script;
            return mechanic;
        }
    };

    // Descricao de um parametro (lida do script da mecanica, para o inspetor).
    struct MechanicParamInfo
    {
        std::string name;                // nome no script ("distancia")
        MechanicValue value;             // valor padrao (define o tipo)
        std::string label;               // texto no inspetor ("Distância")
        std::string hint;                // "objeto", "item", "som", "animacao", "tecla" ou ""
        std::string tooltip;
        float min = 0.0f;
        float max = 0.0f;                // min < max: campo com limites
        std::vector<std::string> options; // lista fechada (combo)
    };

    struct MechanicInfo
    {
        std::string name;                // "Porta"
        std::string script;              // caminho do .lua
        std::string description;
        std::string category;            // "Interação", "Itens", "Combate"...
        std::string icon;                // nome do icone ("door", "coin"...)
        std::vector<std::string> events; // o que ela avisa
        std::vector<std::string> actions;// o que ela sabe fazer
        std::vector<MechanicParamInfo> params;
    };
}
