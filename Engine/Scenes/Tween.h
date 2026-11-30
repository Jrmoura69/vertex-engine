#pragma once

#include "../Math/Easing.h"
#include "../Math/Vector3.h"
#include "Timeline.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

/*
    Movimento suave (tweens): leva um valor de onde esta ate um destino num
    tempo, por uma curva. Os passos formam uma sequencia; passos "juntos"
    andam ao mesmo tempo.

        Mover(porta, cima, 1)  ->  Esperar(0.5)  ->  Mover(porta, baixo, 1)
                                   (Junto: Girar no mesmo segundo)

    O Lua monta com Suave(obj):Mover(...):Girar(...):Depois(fn)
    (ScriptSystem); este arquivo so roda os passos.
*/
namespace Vertex
{
    class Scene;

    struct TweenStep
    {
        enum class Kind { Property, Custom, Wait, Call };

        Kind kind = Kind::Property;
        std::uint64_t object = 0;                          // Property: alvo
        TimelineProperty property = TimelineProperty::Position;
        bool opacity = false;                              // Property: transparencia do material (x)
        std::function<bool(Vector3&)> get;                 // Custom (UI, valor solto)
        std::function<void(const Vector3&)> set;
        std::function<void()> call;                        // Call

        Vector3 to;
        bool relative = false;                             // destino = de onde estava + to
        bool instant = false;                              // "De": poe o valor na hora
        float duration = 0.0f;
        Ease ease = Ease::Smooth;

        // Andamento
        Vector3 from;
        Vector3 target;
        Vector3 origin;                                    // valor antes da 1a vez (para o vai-e-volta)
        bool hasOrigin = false;
    };

    struct TweenGroup
    {
        std::vector<TweenStep> steps;
        float Duration() const;
    };

    struct Tween
    {
        int id = 0;
        std::vector<TweenGroup> groups;
        int loops = 0;             // 0 = uma vez; -1 = sempre; n = mais n vezes
        bool pingPong = false;     // na volta, desfaz o caminho
        bool unscaled = false;     // anda mesmo com o jogo pausado (menus)
        bool paused = false;
        bool done = false;

        int group = 0;
        float time = 0.0f;
        bool reverse = false;
        bool groupStarted = false;
    };

    class TweenPlayer
    {
    public:
        Tween& Create();
        Tween* Find(int id);
        void Update(Scene& scene, float deltaTime, float unscaledDeltaTime);
        void Stop(int id);
        void StopObject(std::uint64_t object);            // para tudo que mexe no objeto
        void Clear();
        size_t ActiveCount() const;

    private:
        bool Read(Scene& scene, TweenStep& step, Vector3& value);
        void Write(Scene& scene, TweenStep& step, const Vector3& value);
        void StartGroup(Scene& scene, Tween& tween, TweenGroup& group);
        void Advance(Scene& scene, Tween& tween, float dt);

        std::vector<std::unique_ptr<Tween>> tweens;
        int nextId = 1;
    };
}
