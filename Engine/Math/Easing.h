#pragma once

/*
    Curvas de suavizacao (usadas pela Linha do Tempo e pelo Movimento suave).

        float t = Easing::Apply(Ease::Smooth, 0.5f);   // 0..1 -> 0..1
*/
namespace Vertex
{
    enum class Ease
    {
        Linear = 0,   // velocidade constante
        Smooth,       // comeca e termina devagar
        Step,         // pula para o proximo valor (sem caminho)
        In,           // comeca devagar
        Out,          // termina devagar
        Back,         // passa um pouco e volta
        Elastic,      // balanca no fim, como mola
        Bounce,       // quica no fim
        Count
    };

    namespace Easing
    {
        float Apply(Ease ease, float t);
        const char* Name(Ease ease);         // "Suave", "Quicar"...
        const char* Id(Ease ease);           // "smooth", "bounce"... (arquivo e Lua)
        Ease FromId(const char* id, Ease fallback = Ease::Smooth);
    }
}
