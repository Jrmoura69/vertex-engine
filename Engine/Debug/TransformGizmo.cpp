#include "TransformGizmo.h"

#include "../Renderer/Camera.h"
#include "../Scenes/GameObject.h"

#include <imgui.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cmath>

namespace Vertex
{
    namespace
    {
        // Elemento (linha, coluna) de uma matriz guardada coluna por coluna.
        float At(const Matrix4& m, int row, int column)
        {
            return m.m[column * 4 + row];
        }
    }

    TransformGizmo::TransformGizmo()
        : operation(Operation::Translate),
          space(Space::World),
          snap(false),
          snapTranslate(0.5f),
          snapRotate(15.0f),
          snapScale(0.1f)
    {
    }

    void TransformGizmo::SetOperation(Operation newOperation)
    {
        operation = newOperation;
    }

    TransformGizmo::Operation TransformGizmo::GetOperation() const
    {
        return operation;
    }

    void TransformGizmo::SetSpace(Space newSpace)
    {
        space = newSpace;
    }

    TransformGizmo::Space TransformGizmo::GetSpace() const
    {
        return space;
    }

    void TransformGizmo::SetSnap(bool enabled)
    {
        snap = enabled;
    }

    bool TransformGizmo::GetSnap() const
    {
        return snap;
    }

    void TransformGizmo::SetSnapValues(float translate, float rotateDegrees, float scale)
    {
        snapTranslate = std::max(translate, 0.001f);
        snapRotate = std::max(rotateDegrees, 0.1f);
        snapScale = std::max(scale, 0.001f);
    }

    void TransformGizmo::SetDrawInWindow(bool enabled)
    {
        drawInWindow = enabled;
    }

    bool TransformGizmo::Manipulate(
        GameObject& object,
        const Camera& camera,
        float x,
        float y,
        float width,
        float height
    )
    {
        Matrix4 world = object.GetWorldMatrix();

        if (!ManipulateMatrix(world, camera, x, y, width, height, true))
        {
            return false;
        }

        ApplyWorldMatrix(object, world);

        // Corpo fisico arrastado: nao sai voando ao soltar.
        RigidBody& body = object.GetBody();
        body.velocity = Vector3(0.0f, 0.0f, 0.0f);
        body.angularVelocity = Vector3(0.0f, 0.0f, 0.0f);

        return true;
    }

    bool TransformGizmo::ManipulateMatrix(
        Matrix4& world,
        const Camera& camera,
        float x,
        float y,
        float width,
        float height,
        bool allowScale
    )
    {
        if (width <= 0.0f || height <= 0.0f)
        {
            return false;
        }

        ImGuizmo::SetOrthographic(false);

        // Desenha por baixo das janelas do ImGui, por cima do jogo.
        if (drawInWindow)
        {
            ImGuizmo::SetDrawlist();
        }
        else
        {
            ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList());
        }
        ImGuizmo::SetRect(x, y, width, height);

        const Matrix4 view = camera.GetViewMatrix();
        const Matrix4 projection = camera.GetProjectionMatrix();

        Operation current = operation;

        if (current == Operation::Scale && !allowScale)
        {
            current = Operation::Translate;
        }

        ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
        float snapValues[3] = { snapTranslate, snapTranslate, snapTranslate };

        if (current == Operation::Rotate)
        {
            op = ImGuizmo::ROTATE;
            snapValues[0] = snapValues[1] = snapValues[2] = snapRotate;
        }
        else if (current == Operation::Scale)
        {
            op = ImGuizmo::SCALE;
            snapValues[0] = snapValues[1] = snapValues[2] = snapScale;
        }

        // Escalar e sempre nos eixos do objeto (no mundo nao faz sentido).
        const ImGuizmo::MODE mode =
            (space == Space::Local || current == Operation::Scale) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

        // Matrix4 guarda coluna por coluna, o mesmo formato do ImGuizmo.
        return ImGuizmo::Manipulate(
            view.m, projection.m, op, mode, world.m, nullptr, snap ? snapValues : nullptr);
    }

    bool TransformGizmo::IsOver() const
    {
        return ImGuizmo::IsOver();
    }

    bool TransformGizmo::IsUsing() const
    {
        return ImGuizmo::IsUsing();
    }

    void TransformGizmo::ApplyWorldMatrix(GameObject& object, const Matrix4& world)
    {
        // Matriz relativa ao pai: inversa(mundo do pai) * mundo.
        Matrix4 local = world;

        if (const GameObject* parent = object.GetParent())
        {
            Matrix4 inverseParent;

            if (Inverse(parent->GetWorldMatrix(), inverseParent))
            {
                local = inverseParent * world;
            }
        }

        Transform& transform = object.GetTransform();

        transform.position = Vector3(At(local, 0, 3), At(local, 1, 3), At(local, 2, 3));

        // Escala = comprimento de cada eixo; o que sobra e a rotacao.
        Vector3 axisX(At(local, 0, 0), At(local, 1, 0), At(local, 2, 0));
        Vector3 axisY(At(local, 0, 1), At(local, 1, 1), At(local, 2, 1));
        Vector3 axisZ(At(local, 0, 2), At(local, 1, 2), At(local, 2, 2));

        Vector3 scale(axisX.Length(), axisY.Length(), axisZ.Length());

        // Matriz espelhada (determinante negativo): escala X negativa.
        if (axisX.Dot(axisY.Cross(axisZ)) < 0.0f)
        {
            scale.x = -scale.x;
        }

        const auto safe = [](float value) { return std::fabs(value) > 1e-8f ? value : 1e-8f; };

        axisX = axisX / safe(scale.x);
        axisY = axisY / safe(scale.y);
        axisZ = axisZ / safe(scale.z);

        transform.scale = scale;

        /*
            O Transform monta R = RotY * RotX * RotZ. Elementos dessa matriz:
              R(1,2) = -sin(x)
              R(0,2) =  sin(y) cos(x),  R(2,2) = cos(y) cos(x)
              R(1,0) =  cos(x) sin(z),  R(1,1) = cos(x) cos(z)
            (coluna 0 = axisX, coluna 1 = axisY, coluna 2 = axisZ)
        */
        const float sinX = std::clamp(-axisZ.y, -1.0f, 1.0f);

        Vector3 rotation;
        rotation.x = std::asin(sinX);

        if (std::fabs(sinX) < 0.9999f)
        {
            rotation.y = std::atan2(axisZ.x, axisZ.z);
            rotation.z = std::atan2(axisX.y, axisY.y);
        }
        else
        {
            // Olhando reto para cima/baixo: Y e Z giram no mesmo eixo.
            rotation.y = std::atan2(-axisX.z, axisX.x);
            rotation.z = 0.0f;
        }

        transform.rotation = rotation;
    }

    bool TransformGizmo::Inverse(const Matrix4& matrix, Matrix4& outInverse)
    {
        // Inversa geral 4x4 por cofatores (formula classica).
        const float* m = matrix.m;
        float inv[16];

        inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
        inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
        inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
        inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
        inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
        inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
        inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
        inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
        inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
        inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
        inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
        inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
        inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
        inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
        inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
        inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

        const float determinant = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];

        if (std::fabs(determinant) < 1e-12f)
        {
            return false;
        }

        const float inverseDeterminant = 1.0f / determinant;

        for (int i = 0; i < 16; ++i)
        {
            outInverse.m[i] = inv[i] * inverseDeterminant;
        }

        return true;
    }
}
