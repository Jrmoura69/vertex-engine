#pragma once

#include <map>
#include <string>
#include <vector>

/*
    Reacoes: "Quando <algo acontecer> -> Fazer <isto, depois isto...>"

    Ficam no proprio objeto (aba Reacoes do Inspetor), sem arquivo. Por baixo
    cada reacao vira um caminho de script visual: o gatilho e um bloco de
    evento ("event.world", "event.collision"...) e cada passo e um bloco de
    acao ("action.sound", "action.send"...), com os mesmos valores dos
    blocos. Por isso da para abrir as reacoes em blocos a qualquer hora.

        Reaction r;
        r.when = "event.world";
        r.values = { { "objeto", "Porta" }, { "evento", "Abriu" } };
        r.steps.push_back({ "action.setActive", { { "objeto", "Luz da sala" }, { "ligado", "true" } } });
*/
namespace Vertex
{
    struct ReactionStep
    {
        std::string type;                                // bloco de acao ou de fluxo ("action.sound", "flow.wait")
        std::map<std::string, std::string> values;       // pino -> valor

        bool operator==(const ReactionStep& other) const { return type == other.type && values == other.values; }
    };

    struct Reaction
    {
        std::string when = "event.start";               // bloco de evento
        std::map<std::string, std::string> values;       // valores do gatilho
        std::vector<ReactionStep> steps;
        bool once = false;                               // so na primeira vez
        bool enabled = true;

        bool operator==(const Reaction& other) const
        {
            return when == other.when && values == other.values && steps == other.steps && once == other.once && enabled == other.enabled;
        }
    };
}
