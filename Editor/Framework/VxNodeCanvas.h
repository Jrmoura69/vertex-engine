#pragma once

// VertexUI: area de blocos ligados por fios (Script Visual). O desenho e o
// mouse ficam aqui; quem usa so descreve os blocos e reage ao resultado.
//
//   VertexNodeCanvas::State estado;               // guardado pelo painel
//   auto r = VertexNodeCanvas::Draw("##grafo", w, h, estado, blocos, fios);
//   if (r.linkRequested) grafo.Link(...);

#include <cstdint>
#include <string>
#include <vector>

namespace VertexEditor
{
    struct VxPinView
    {
        std::string id;
        std::string label;
        bool flow = false;             // fluxo (triangulo branco) ou dado (bolinha colorida)
        std::uint32_t color = 0xFFFFFFFF;
        std::string valueText;         // valor escrito (entrada sem fio)
    };

    struct VxNodeView
    {
        int id = 0;
        float x = 0.0f, y = 0.0f;      // canto de cima (unidades do grafico)
        std::string title;
        std::uint32_t headerColor = 0xFF606060;
        std::vector<VxPinView> inputs;
        std::vector<VxPinView> outputs;
        bool selected = false;
        bool error = false;
    };

    struct VxLinkView
    {
        int fromNode = 0;
        std::string fromPin;
        int toNode = 0;
        std::string toPin;
        std::uint32_t color = 0xFFFFFFFF;
        bool flow = false;
    };

    struct VxNodeCanvasResult
    {
        bool hovered = false;
        int clickedNode = -1;          // apertou num bloco
        int doubleClickedNode = -1;
        bool clickedEmpty = false;
        bool rightClicked = false;     // botao direito sem arrastar
        int rightClickedNode = -1;     // -1 = no vazio
        float graphX = 0.0f, graphY = 0.0f;   // onde (unidades do grafico)

        int movingNode = -1;           // arrastando blocos: quanto andou neste frame
        float moveX = 0.0f, moveY = 0.0f;
        bool moveFinished = false;

        bool linkRequested = false;    // soltou um fio num pino
        int fromNode = 0, toNode = 0;
        std::string fromPin, toPin;

        bool linkDroppedEmpty = false; // soltou um fio no vazio (oferecer blocos)
        int pendingNode = 0;
        std::string pendingPin;
        bool pendingFromOutput = true;

        bool unlinkRequested = false;  // Alt+clique num pino: tira os fios
        int unlinkNode = 0;
        std::string unlinkPin;
        bool unlinkInput = true;
    };

    class VertexNodeCanvas
    {
    public:
        struct State
        {
            float panX = 40.0f, panY = 40.0f, zoom = 1.0f;
            int draggingNode = -1;
            bool panning = false;
            bool rightMoved = false;
            int linkNode = 0;
            std::string linkPin;
            bool linkFromOutput = true;
            bool linking = false;
            std::uint32_t linkColor = 0xFFFFFFFF;
        };

        static VxNodeCanvasResult Draw(const char* id, float width, float height, State& state, const std::vector<VxNodeView>& nodes,
                                       const std::vector<VxLinkView>& links);

        // Centraliza a vista nos blocos.
        static void Frame(State& state, const std::vector<VxNodeView>& nodes, float width, float height);
    };
}
