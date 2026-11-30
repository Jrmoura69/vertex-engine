#pragma once

// VertexUI: area da Linha do Tempo (regua de segundos, uma linha por trilha,
// quadros-chave em losango e a agulha da hora). O desenho e o mouse ficam
// aqui; o painel so descreve as linhas e reage ao resultado.
//
//   VertexTimelineCanvas::State estado;
//   auto r = VertexTimelineCanvas::Draw("##linha", w, h, estado, linhas, duracao);
//   if (r.timeChanged) hora = estado.time;

#include <cstdint>
#include <string>
#include <vector>

namespace VertexEditor
{
    struct VxTimelineKeyView
    {
        float time = 0.0f;
        std::string label;              // texto ao lado (evento, som)
        bool step = false;              // quadrado (pula) em vez de losango
    };

    struct VxTimelineRowView
    {
        std::string label;              // "Porta · Posição"
        std::uint32_t color = 0xFFFFFFFF;
        std::vector<VxTimelineKeyView> keys;
        bool dimmed = false;            // trilha desligada
        bool connect = true;            // faixa ligando os quadros (sim nas continuas, nao em som/evento)
    };

    struct VxTimelineCanvasResult
    {
        bool timeChanged = false;       // arrastou a agulha / clicou na regua
        bool scrubbing = false;         // ainda arrastando a agulha
        bool selectionChanged = false;
        bool keyMoved = false;          // arrastou um quadro (state.selectedRow/Key, nova hora em moveTime)
        float moveTime = 0.0f;
        bool moveFinished = false;
        bool addKey = false;            // duplo clique numa linha vazia
        int addRow = -1;
        float addTime = 0.0f;
        bool rowContext = false;        // botao direito
        int contextRow = -1;
        int contextKey = -1;
        bool deleteKey = false;         // Delete com quadro escolhido
    };

    class VertexTimelineCanvas
    {
    public:
        struct State
        {
            float time = 0.0f;          // agulha
            float scroll = 0.0f;        // segundos no comeco da vista
            float pixelsPerSecond = 120.0f;
            int selectedRow = -1;
            int selectedKey = -1;
            bool draggingTime = false;
            bool draggingKey = false;
            float dragOffset = 0.0f;
        };

        static VxTimelineCanvasResult Draw(const char* id, float width, float height, State& state, const std::vector<VxTimelineRowView>& rows,
                                           float length, float labelWidth = 190.0f);

        // Cabe a duracao inteira na largura.
        static void Fit(State& state, float length, float width, float labelWidth = 190.0f);
    };
}
