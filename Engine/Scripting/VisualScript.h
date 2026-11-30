#pragma once

/*
    ================================================================
    Scripts visuais (.vgraph): blocos ligados por fios, sem digitar codigo
    ================================================================

    Um grafico tem blocos (nos) e fios (ligacoes):

      [Ao tocar] --> [Se (Nome de outro == "Jogador")] --sim--> [Somar ao valor "moedas" 1] --> [Destruir Este objeto]

      - Eventos (Ao comecar, A cada frame, Ao tocar, Ao apertar tecla...)
        comecam um caminho (fio branco de "fluxo").
      - Acoes fazem algo (mover, tocar som, carregar cena...).
      - Valores (Numero, Este objeto, Posicao de, Somar...) entram nas acoes
        pelos fios coloridos. Pino sem fio usa o valor escrito no bloco.

    A engine TRADUZ o grafico para Lua (CompileToLua) e roda pelo mesmo
    ScriptSystem dos scripts .lua: funciona no Play, no jogo exportado e com
    recarga ao salvar. "Esperar" usa corrotinas do Lua.

    Arquivo:
        {
          "format": "vertex-graph", "version": 1,
          "nodes": [ { "id": 1, "type": "event.start", "position": [40, 60], "values": {} },
                     { "id": 2, "type": "action.log", "position": [300, 60], "values": { "texto": "Oi!" } } ],
          "links": [ { "from": [1, "then"], "to": [2, "in"] } ]
        }
*/

#include <map>
#include <string>
#include <vector>

namespace Vertex
{
    enum class PinKind { Flow, Number, Bool, Text, Vector, Object, Any };

    struct PinDef
    {
        std::string id;
        std::string label;
        PinKind kind = PinKind::Flow;
        std::string defaultValue;          // valor quando nao ha fio (texto: "2", "true", "0,1,0", "E")
        std::string editor;                // "key", "scene", "sound", "prefab", "screen", "compare" ou ""
    };

    struct NodeDef
    {
        std::string type;                  // "event.start", "action.move"...
        std::string title;                 // "Ao começar"
        std::string category;              // "Eventos", "Fluxo", "Ações", "Valores", "Matemática", "Lógica"
        std::string help;
        std::vector<PinDef> inputs;
        std::vector<PinDef> outputs;
        bool event = false;

        const PinDef* Input(const std::string& id) const;
        const PinDef* Output(const std::string& id) const;
    };

    // Todos os tipos de bloco, na ordem do menu.
    const std::vector<NodeDef>& VisualNodeCatalog();
    const NodeDef* FindNodeDef(const std::string& type);

    struct GraphNode
    {
        int id = 0;
        std::string type;
        float x = 0.0f, y = 0.0f;
        std::map<std::string, std::string> values;   // pino -> valor escrito no bloco
        std::string comment;
    };

    struct GraphLink
    {
        int fromNode = 0;
        std::string fromPin;
        int toNode = 0;
        std::string toPin;
    };

    struct VisualGraph
    {
        std::vector<GraphNode> nodes;
        std::vector<GraphLink> links;

        GraphNode* Find(int id);
        const GraphNode* Find(int id) const;
        int NextId() const;

        // Valor do pino de entrada: o escrito no bloco ou o padrao.
        std::string Value(const GraphNode& node, const std::string& pin) const;

        // Pode ligar? (tipos combinam, nao liga no mesmo bloco, fluxo -> fluxo).
        // Ligar substitui o fio que ja estava na entrada (dado) ou na saida (fluxo).
        bool CanLink(int fromNode, const std::string& fromPin, int toNode, const std::string& toPin, std::string* why = nullptr) const;
        bool Link(int fromNode, const std::string& fromPin, int toNode, const std::string& toPin, std::string* why = nullptr);
        void Unlink(int node, const std::string& pin, bool input);
        void Remove(int node);

        const GraphLink* LinkInto(int node, const std::string& pin) const;    // fio que chega numa entrada

        std::string SaveToString() const;
        bool LoadFromString(const std::string& text, std::string& error);
    };

    struct CompileResult
    {
        bool ok = false;
        std::string lua;
        std::vector<std::string> errors;       // "Bloco 'Mover' (3): ..."
        std::vector<std::string> warnings;     // blocos soltos, eventos sem nada
    };

    // className: nome da tabela Lua (o nome do arquivo, sem espacos).
    CompileResult CompileToLua(const VisualGraph& graph, const std::string& className);

    // Le o .vgraph e traduz (usado pelo ScriptSystem).
    bool CompileGraphText(const std::string& text, const std::string& className, std::string& lua, std::string& error);

    const char* PinKindName(PinKind kind);
}
