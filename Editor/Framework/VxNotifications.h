#pragma once

// Avisos que aparecem no canto da tela e somem sozinhos ("Cena salva",
// "Erro ao exportar"...). A fila nao depende do Dear ImGui (VertexUI desenha).

#include <string>
#include <vector>

namespace VertexEditor
{
    enum class VxNotifyKind { Info, Success, Warning, Error };

    struct VxNotification
    {
        std::string text;
        VxNotifyKind kind = VxNotifyKind::Info;
        float duration = 4.0f;   // segundos
        float age = 0.0f;
        int count = 1;           // repetidas viram "(x3)"

        float Remaining() const { return duration - age; }
        // 0 a 1: entra nos primeiros 0,2 s e some no ultimo 0,4 s.
        float Opacity() const;
    };

    class VxNotificationQueue
    {
    public:
        // Igual a ultima (mesmo texto e tipo, ainda na tela) = soma no contador.
        void Push(const std::string& text, VxNotifyKind kind = VxNotifyKind::Info, float seconds = 4.0f);
        void Update(float deltaTime);
        void Clear() { items.clear(); }

        const std::vector<VxNotification>& Items() const { return items; }
        size_t MaxVisible = 5;   // mais que isso: as mais velhas saem

    private:
        std::vector<VxNotification> items;
    };
}
