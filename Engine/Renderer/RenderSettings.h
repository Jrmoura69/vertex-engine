#pragma once

#include "../Math/Vector3.h"

#include <string>

class Texture;

namespace Vertex
{
    /*
        Aparencia da cena (vai para o arquivo .vscene, em "environment"):
        ceu, nevoa e pos-processamento.

            scene.GetSky().mode = SkyMode::Gradient;
            scene.GetFog().enabled = true;
            scene.GetPostProcess().bloomIntensity = 0.8f;
    */
    enum class SkyMode
    {
        Color,    // cor solida (a "cor do fundo")
        Gradient, // ceu calculado: topo, horizonte, chao e o disco do sol
        Texture,  // foto panoramica 360 (imagem 2:1, "equiretangular")
        Physical  // ceu fisico: atmosfera calculada, hora do dia, nuvens e estrelas
    };

    struct SkySettings
    {
        SkyMode mode = SkyMode::Color;

        Vector3 topColor = Vector3(0.22f, 0.42f, 0.78f);
        Vector3 horizonColor = Vector3(0.72f, 0.82f, 0.92f);
        Vector3 groundColor = Vector3(0.32f, 0.30f, 0.28f);
        bool sunDisk = true;

        // SkyMode::Texture
        std::string texturePath;
        Texture* texture = nullptr;

        float intensity = 1.0f;   // brilho do ceu (e dos reflexos)
        float rotation = 0.0f;    // gira a foto do ceu (graus)

        // Superficies lisas e metais refletem o ceu.
        bool reflections = true;

        // Luz ambiente vinda do ceu (iluminacao indireta): cada superficie
        // recebe a luz da parte do ceu para onde esta virada (azul por cima,
        // laranja no fim da tarde...). Desligado: usa a "Luz ambiente" fixa.
        bool ambientFromSky = false;
        float skyLight = 1.0f;     // forca dessa luz

        // ---- SkyMode::Physical ----
        float timeOfDay = 15.0f;        // horas (0 a 24)
        float timeSpeed = 0.0f;         // horas de jogo por minuto real (0 = parado)
        float sunAzimuth = 0.0f;        // graus: gira o caminho do sol
        float sunMaxElevation = 60.0f;  // graus: altura do sol ao meio-dia
        float turbidity = 2.5f;         // ar limpo (1) ate nevoento (10)
        float clouds = 0.35f;           // quanto do ceu tem nuvem (0 a 1)
        float cloudSpeed = 1.0f;        // vento das nuvens
        bool stars = true;              // estrelas a noite
        bool drivesSun = true;          // o sol (direcao, cor e forca) segue a hora
    };

    /*
        Sombras do sol.
        cascades = false: cobrem a esfera "Centro/Raio" da cena (fixa).
        cascades = true : seguem a camera em 3 faixas (perto = mais
        nitida, longe = mais grossa) ate 'distance' metros. Bom para
        cenarios grandes e mundo aberto.
    */
    struct ShadowSettings
    {
        bool cascades = false;
        float distance = 60.0f;
    };

    struct FogSettings
    {
        bool enabled = false;
        Vector3 color = Vector3(0.62f, 0.68f, 0.75f);
        float start = 15.0f;   // metros: comeca aqui
        float end = 90.0f;     // e cobre tudo daqui em diante
        bool affectsSky = true; // o horizonte some na nevoa
    };

    struct PostProcessSettings
    {
        float exposure = 1.0f;          // brilho geral

        bool bloom = true;              // o que e muito claro "vaza" luz
        float bloomThreshold = 1.0f;    // a partir de que brilho
        float bloomIntensity = 0.35f;

        bool antiAliasing = true;       // FXAA: suaviza os serrilhados

        // Correcao de cor
        float contrast = 1.0f;
        float saturation = 1.0f;
        Vector3 tint = Vector3(1.0f, 1.0f, 1.0f);
        float vignette = 0.0f;          // escurece os cantos (0 a 1)

        // Oclusao de ambiente (SSAO): cantos, frestas e o chao embaixo dos
        // objetos ficam mais escuros, como na vida real.
        bool ssao = false;
        float ssaoRadius = 0.8f;        // metros
        float ssaoIntensity = 0.8f;     // 0 a 2
    };
}
