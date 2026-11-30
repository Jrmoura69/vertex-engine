#pragma once

#include "../Math/Vector3.h"
#include "RenderSettings.h"

/*
    Contas do ceu fisico que nao precisam da placa de video:
      - onde esta o sol (e a lua) para uma hora do dia;
      - a cor e a forca da luz do sol depois de atravessar o ar;
      - harmonicos esfericos (SH): a luz do ceu inteiro resumida em 9 cores,
        usada como luz ambiente (iluminacao indireta).

    O shader do ceu (Shaders/sky.frag) usa a mesma atmosfera.
*/
namespace Vertex
{
    struct SunState
    {
        Vector3 direction;     // para onde os raios viajam (como DirectionalLight)
        Vector3 color;         // cor da luz (0 a 1)
        float intensity = 0.0f;
        float elevation = 0.0f; // graus acima do horizonte (do sol; negativo = noite)
        bool night = false;     // a luz e a da lua
    };

    namespace SkyModel
    {
        // Direcao para o sol (unitaria, apontando para o ceu) na hora dada.
        Vector3 SunToward(const SkySettings& sky);

        // Luz principal da cena para a hora: sol (dia) ou lua (noite).
        SunState ComputeSun(const SkySettings& sky);

        // Transmitancia do ar (0 a 1 por cor) olhando para uma direcao com
        // essa altura (y da direcao unitaria).
        Vector3 Transmittance(float directionY, float turbidity);

        // Soma de luz em SH de 9 termos a partir de uma imagem equiretangular
        // (RGBA float, linha 0 = ceu de cima ou de baixo conforme 'topRowUp').
        void ProjectEquirect(const float* rgba, int width, int height, bool topRowUp, Vector3 out[9]);

        // Converte radiancia em SH para "luz ambiente" (irradiancia / pi) e
        // le numa direcao.
        void RadianceToIrradiance(Vector3 sh[9]);
        Vector3 EvaluateSH(const Vector3 sh[9], const Vector3& normal);

        // Mistura duas luzes em SH (t = 0 a, 1 b).
        void LerpSH(const Vector3 a[9], const Vector3 b[9], float t, Vector3 out[9]);
    }
}
