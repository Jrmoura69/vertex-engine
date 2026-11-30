#pragma once

#include "../Math/Easing.h"
#include "../Math/Vector3.h"

#include <string>
#include <vector>

/*
    Linha do Tempo: coisas que mudam com o tempo (porta subindo, luz
    acendendo, camera passeando, som e eventos na hora certa).

    Fica no objeto dono (como as Reacoes). Cada trilha mexe numa propriedade
    de um alvo: o proprio dono (alvo vazio), um filho dele pelo nome ou
    qualquer objeto da cena. As trilhas de camera mexem na camera do jogo.

    Quadros-chave guardam o valor numa hora; entre dois quadros o valor anda
    pela curva do primeiro (Suave, Linear, Quicar...). Som e Evento disparam
    quando a reproducao passa pela hora do quadro.
*/
namespace Vertex
{
    class GameObject;
    class Scene;

    enum class TimelineProperty
    {
        Position = 0,    // local, metros
        Rotation,        // local, graus
        Scale,
        Active,          // ligado (x > 0.5)
        Color,           // cor do material (0 a 1)
        LightIntensity,  // x
        LightColor,
        CameraPosition,  // camera do jogo
        CameraRotation,  // graus (inclinacao, giro, rolagem)
        CameraFov,       // x, graus
        Sound,           // text = arquivo; x = volume
        Event,           // text = nome do evento (avisado pelo dono)
        Count
    };

    enum class TimelineValueKind
    {
        Vector,
        Number,
        Toggle,
        Color,
        Trigger   // som e evento
    };

    struct TimelineKey
    {
        float time = 0.0f;
        Vector3 value;
        std::string text;
        Ease ease = Ease::Smooth;

        bool operator==(const TimelineKey& o) const
        {
            return time == o.time && value.x == o.value.x && value.y == o.value.y && value.z == o.value.z && text == o.text && ease == o.ease;
        }
    };

    struct TimelineTrack
    {
        std::string target;     // "" = dono
        TimelineProperty property = TimelineProperty::Position;
        std::vector<TimelineKey> keys;   // sempre em ordem de tempo
        bool enabled = true;

        void Sort();
        // Poe (ou troca, se ja houver um a menos de 1 ms) um quadro na hora. Devolve o indice.
        int SetKey(float time, const Vector3& value, const std::string& text = std::string(), Ease ease = Ease::Smooth);
        bool operator==(const TimelineTrack& o) const { return target == o.target && property == o.property && keys == o.keys && enabled == o.enabled; }
    };

    struct Timeline
    {
        std::string name = "Animação";
        float length = 3.0f;      // segundos
        bool loop = false;
        bool playOnStart = false;
        float speed = 1.0f;
        std::vector<TimelineTrack> tracks;

        TimelineTrack* FindTrack(const std::string& target, TimelineProperty property);
        TimelineTrack& GetOrAddTrack(const std::string& target, TimelineProperty property);
        bool operator==(const Timeline& o) const
        {
            return name == o.name && length == o.length && loop == o.loop && playOnStart == o.playOnStart && speed == o.speed && tracks == o.tracks;
        }
    };

    namespace TimelineEval
    {
        const char* PropertyName(TimelineProperty property);   // "Posição"
        const char* PropertyId(TimelineProperty property);     // "position"
        bool PropertyFromId(const std::string& id, TimelineProperty& out);
        TimelineValueKind Kind(TimelineProperty property);
        bool IsCamera(TimelineProperty property);

        // Alvo da trilha: "" = dono; senao um descendente com esse nome; senao a cena.
        GameObject* ResolveTarget(Scene& scene, GameObject& owner, const std::string& target);

        // Valor da trilha na hora (so propriedades continuas). false se nao tem quadros.
        bool Sample(const TimelineTrack& track, float time, Vector3& out);

        // Le e escreve a propriedade (rotacao em graus). target pode ser nulo nas de camera.
        bool Read(Scene& scene, GameObject* target, TimelineProperty property, Vector3& out);
        void Write(Scene& scene, GameObject* target, TimelineProperty property, const Vector3& value);

        // Aplica todas as trilhas continuas na hora.
        void Apply(Scene& scene, GameObject& owner, const Timeline& timeline, float time);

        // Quadros de som/evento que a reproducao passou de 'from' (exclusivo) ate 'to' (inclusivo).
        struct Trigger
        {
            const TimelineTrack* track;
            const TimelineKey* key;
        };
        void Triggers(const Timeline& timeline, float from, float to, std::vector<Trigger>& out);
    }
}
