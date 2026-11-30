#pragma once

#include <cstdint>
#include <vector>

namespace VertexEditor
{
    /*
        Gestos de toque do editor (celular, tablet, tela de toque).

        Recebe os dedos (posicao em pontos da janela) e devolve, a cada
        quadro, o que o usuario fez:

          1 dedo arrastando      -> drag (o viewport gira a camera)
          2 dedos                -> pan (arrastar a vista) e pinch (zoom)
          toque rapido           -> tap
          dois toques rapidos    -> doubleTap (focar)
          segurar parado         -> longPress (menu, como o botao direito)

        Sem SDL e sem ImGui: o EditorApp passa os eventos e le o resultado.
        Testado no cenario 53.
    */
    class TouchGestures
    {
    public:
        struct Frame
        {
            int fingers = 0;              // dedos na tela agora
            float dragX = 0.0f, dragY = 0.0f;   // 1 dedo: quanto andou neste quadro (depois da folga)
            float panX = 0.0f, panY = 0.0f;     // 2+ dedos: quanto o meio deles andou
            float pinch = 0.0f;           // 2+ dedos: quanto a distancia entre eles mudou (> 0 = abrindo)
            bool tap = false;
            bool doubleTap = false;
            bool longPress = false;
            float x = 0.0f, y = 0.0f;     // onde (tap, longPress, doubleTap) ou o 1o dedo
            float startX = 0.0f, startY = 0.0f;  // onde o 1o dedo encostou
            bool moved = false;           // o 1o dedo passou da folga
            bool multi = false;           // ja houve 2 dedos desde que o 1o encostou
            bool held = false;            // o 1o dedo ficou parado ate o longPress antes de andar
        };

        void Down(std::uint64_t id, float x, float y, double time);
        void Move(std::uint64_t id, float x, float y);
        void Up(std::uint64_t id, float x, float y, double time);
        void Cancel();

        // Chame todo quadro (segurar parado vira longPress pelo tempo).
        void Update(double time);

        // O que aconteceu desde a ultima chamada (zera os movimentos e eventos).
        Frame Take();

        int Fingers() const { return static_cast<int>(fingers.size()); }
        bool Active() const { return !fingers.empty(); }

        // Ajustes (em pontos e segundos).
        float slop = 10.0f;               // andar menos que isso ainda e "parado"
        double longPressTime = 0.5;
        double tapTime = 0.3;             // toque mais longo nao e tap
        double doubleTapTime = 0.35;
        float doubleTapDistance = 40.0f;

    private:
        struct Finger
        {
            std::uint64_t id;
            float x, y;
        };

        void Centroid(float& x, float& y, float& spread) const;

        std::vector<Finger> fingers;
        Frame pending;
        double downTime = 0.0;
        float lastX = 0.0f, lastY = 0.0f;          // 1 dedo: ultima posicao usada para o drag
        float centerX = 0.0f, centerY = 0.0f, spread = 0.0f;   // 2+ dedos
        bool longPressSent = false;
        double lastTapTime = -10.0;
        float lastTapX = 0.0f, lastTapY = 0.0f;
    };
}
