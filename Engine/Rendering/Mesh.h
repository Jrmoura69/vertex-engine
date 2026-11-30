#pragma once

#include <vector>
#include "Vertex.h"

namespace Vertex
{
    /*
        Malha na memoria da CPU (vertices + indices).
        Para desenhar, o Renderer envia isto para a GPU (GPUMesh).

        Triangulos devem estar em sentido ANTI-HORARIO vistos de fora
        (o Renderer descarta as faces de tras).
    */
    class Mesh
    {
    public:
        Mesh();

        void SetVertices(const std::vector<Vertex>& vertices);
        void SetIndices(const std::vector<unsigned int>& indices);

        const std::vector<Vertex>& GetVertices() const;
        const std::vector<unsigned int>& GetIndices() const;

        size_t GetVertexCount() const;
        size_t GetIndexCount() const;

        bool IsEmpty() const;

        // Tem vertices presos a ossos (animacao com esqueleto)?
        bool IsSkinned() const;

        // Caixa que envolve a malha. false se a malha estiver vazia.
        bool GetBounds(Vector3& outMin, Vector3& outMax) const;

        void Clear();

        // Pinta todos os vertices de uma cor (multiplica a textura).
        void SetVertexColor(const Vector3& color);

        static Mesh CreateTriangle();

        // Cubo de lado 2 (de -1 a 1).
        static Mesh CreateCube();

        // Plano horizontal (XZ) virado para +Y.
        // uvRepeat = quantas vezes a textura se repete.
        static Mesh CreatePlane(float size = 10.0f, float uvRepeat = 1.0f);

        // Esfera de raio 1.
        static Mesh CreateSphere(int segments = 32, int rings = 16);

        // Cilindro em pe (eixo Y): raio 1, de -1 a 1 (rodas, barris, colunas).
        static Mesh CreateCylinder(int segments = 32);

    private:
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        bool skinned = false;
    };
}
