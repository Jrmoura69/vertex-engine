#pragma once

#include "../Scenes/Reaction.h"
#include "VisualScript.h"

#include <string>
#include <vector>

namespace Vertex
{
    class GameObject;
    class Scene;
    struct MechanicInfo;

    namespace Reactions
    {
        // Gatilhos ("Quando...") e passos ("Fazer...") que a aba aceita, na ordem do menu.
        const std::vector<std::string>& Triggers();
        const std::vector<std::string>& Steps();

        // Frase curta: "Quando Porta: Abriu", "Tocar som passos.wav".
        std::string Describe(const Reaction& reaction);
        std::string Describe(const ReactionStep& step);

        // Reacoes -> script visual (uma linha de blocos por reacao).
        VisualGraph ToGraph(const std::vector<Reaction>& reactions);

        // Reacoes -> Lua (pelo script visual). false + erro se algo nao fecha.
        bool Compile(const std::vector<Reaction>& reactions, std::string& lua, std::string& error);

        // Chave que muda quando as reacoes mudam (para recarregar no Play).
        std::string Key(const std::vector<Reaction>& reactions);

        // Sugestoes pelo tipo do objeto (mecanicas, luz, gatilho, veiculo...).
        struct Suggestion
        {
            std::string label;      // "Quando abrir: tocar um som"
            Reaction reaction;
        };

        // library: descricao das mecanicas (para saber os eventos de cada uma).
        std::vector<Suggestion> Suggest(const GameObject& object, const Scene& scene, const std::vector<MechanicInfo>& library);

        // Nome do objeto do jogador na cena ("" se nao achar).
        std::string FindPlayerName(const Scene& scene);
    }
}
