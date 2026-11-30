#pragma once

#include "../Math/Matrix4.h"

namespace Vertex
{
    class Camera;
    class GameObject;
    class Transform;

    /*
        Setas de mover, aneis de girar e cubos de escalar desenhados
        sobre o objeto selecionado (biblioteca ImGuizmo). Arrastar com o
        mouse altera o Transform do objeto.

        Uso (entre DebugUI::BeginFrame e EndFrame):

            gizmo.SetOperation(TransformGizmo::Operation::Rotate);
            if (gizmo.Manipulate(objeto, camera, larguraTela, alturaTela))
            {
                // objeto foi alterado neste frame
            }

        Funciona com objetos filhos (o resultado vira posicao relativa ao
        pai) e com corpos fisicos (a velocidade e zerada enquanto arrasta).
    */
    class TransformGizmo
    {
    public:
        enum class Operation
        {
            Translate,
            Rotate,
            Scale
        };

        // World: eixos do mundo. Local: eixos do proprio objeto.
        enum class Space
        {
            World,
            Local
        };

        TransformGizmo();

        void SetOperation(Operation operation);
        Operation GetOperation() const;

        void SetSpace(Space space);
        Space GetSpace() const;

        // Encaixe: move de 'translate' em 'translate' unidades, gira de
        // 'rotateDegrees' em 'rotateDegrees', escala de 'scale' em 'scale'.
        void SetSnap(bool enabled);
        bool GetSnap() const;
        void SetSnapValues(float translate, float rotateDegrees, float scale);
        float GetSnapTranslate() const { return snapTranslate; }
        float GetSnapRotate() const { return snapRotate; }
        float GetSnapScale() const { return snapScale; }

        // Desenha sobre a area (x, y, largura, altura) em pixels da janela
        // e aplica o arraste. true se o objeto mudou neste frame.
        bool Manipulate(GameObject& object, const Camera& camera,
                        float x, float y, float width, float height);

        // O mouse esta sobre o gizmo / arrastando. Nesses casos o clique
        // e do gizmo, e o jogo deve ignora-lo.
        // true: desenha na janela do ImGui atual (o editor chama Manipulate
        // dentro do painel da cena). false (padrao): por cima do jogo,
        // atras das janelas.
        void SetDrawInWindow(bool enabled);

        // Mesmo gizmo sobre uma matriz qualquer (ex.: a camera do jogo).
        // allowScale = false: no modo Escalar mostra as setas de mover.
        bool ManipulateMatrix(Matrix4& world, const Camera& camera, float x, float y, float width, float height, bool allowScale);

        bool IsOver() const;
        bool IsUsing() const;

        // ---- Matematica (publica para os testes) ----

        // Coloca o objeto na matriz de MUNDO dada, convertendo para
        // posicao/rotacao/escala relativas ao pai. A rotacao segue a
        // ordem do Transform (Y, depois X, depois Z).
        static void ApplyWorldMatrix(GameObject& object, const Matrix4& world);

        static bool Inverse(const Matrix4& matrix, Matrix4& outInverse);

    private:
        Operation operation;
        Space space;

        bool snap;
        float snapTranslate;
        float snapRotate;
        float snapScale;
        bool drawInWindow = false;
    };
}
