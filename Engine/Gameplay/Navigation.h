#pragma once

#include "../Math/Vector3.h"

#include <cstdint>
#include <vector>

namespace Vertex
{
    class Scene;

    /*
        ================================================================
        NAVEGACAO
        ================================================================

        A engine descobre por onde da para andar e acha caminhos que
        contornam paredes, caixas e buracos.

        Como funciona: a area da cena e dividida numa grade (celulas de
        'cellSize' metros). Para cada celula um raycast de cima para baixo
        acha o chao; ela e "andavel" se o chao nao for inclinado demais e
        houver espaco livre acima (altura do agente). Duas celulas vizinhas
        se ligam se a diferenca de altura couber num degrau e nada
        bloquear a passagem entre elas. Por fim as bordas sao afastadas
        pelo raio do agente, para ninguem raspar nas paredes.

        Os caminhos usam A* nessa grade e depois sao "esticados" (os
        pontos desnecessarios saem), ficando retos onde da.

        Ignora corpos dinamicos, personagens e gatilhos (eles se movem).
        Limite: uma altura por celula (nao ha andares sobrepostos, como
        uma ponte sobre um caminho; vale o andar de cima).

            NavigationGrid& nav = scene.GetNavigation();
            nav.Build(scene, scene.GetNavigationSettings());
            std::vector<Vector3> caminho;
            if (nav.FindPath(de, para, caminho)) ...
    */
    struct NavigationSettings
    {
        bool enabled = true;             // gera sozinha quando alguem precisa (Play)
        float cellSize = 0.4f;           // metros; menor = mais preciso e mais lento
        float agentRadius = 0.4f;        // distancia minima das paredes
        float agentHeight = 1.8f;        // espaco livre acima do chao
        float maxStep = 0.4f;            // degrau mais alto que sobe
        float maxSlope = 45.0f;          // rampa mais inclinada (graus)
        bool autoBounds = true;          // area = tudo que tem colisor parado
        Vector3 boundsMin = Vector3(-50.0f, -10.0f, -50.0f);
        Vector3 boundsMax = Vector3(50.0f, 30.0f, 50.0f);
    };

    class NavigationGrid
    {
    public:
        static constexpr int MaxCellsPerSide = 600;

        // Gera a grade a partir dos colisores da cena. false = nada andavel.
        bool Build(Scene& scene, const NavigationSettings& settings);
        void Clear();

        bool IsBuilt() const { return built; }
        int GetWidth() const { return width; }
        int GetDepth() const { return depth; }
        float GetCellSize() const { return cellSize; }
        const Vector3& GetOrigin() const { return origin; }   // canto (x, z) da celula 0
        int GetWalkableCount() const { return walkableCount; }
        float GetBuildMilliseconds() const { return buildMs; }

        // Caminho de 'from' ate 'to' (pontos no chao, o ultimo e o destino
        // ou o ponto andavel mais perto dele). false = sem caminho.
        bool FindPath(const Vector3& from, const Vector3& to, std::vector<Vector3>& outPath) const;

        bool IsWalkable(const Vector3& point) const;
        // Ponto andavel mais perto (ate 'maxDistance' metros na horizontal).
        bool ClosestWalkable(const Vector3& point, Vector3& outPoint, float maxDistance = 3.0f) const;
        // Altura do chao andavel em (x, z). false = fora da grade ou nao andavel.
        bool GroundHeight(const Vector3& point, float& outHeight) const;

        // Para desenhar no editor.
        bool CellWalkable(int x, int z) const;
        float CellHeight(int x, int z) const;
        Vector3 CellCenter(int x, int z) const;

    private:
        enum Edge : std::uint8_t { PosX = 1, NegX = 2, PosZ = 4, NegZ = 8 };

        struct Cell
        {
            float height = 0.0f;
            bool ground = false;          // achou chao
            bool walkable = false;        // andavel depois de tudo
            std::uint8_t edges = 0;       // passagens abertas (Edge)
        };

        int Index(int x, int z) const { return z * width + x; }
        bool CellOf(const Vector3& point, int& x, int& z) const;
        bool Connected(int x, int z, int dx, int dz) const;   // inclui diagonais sem cortar canto
        bool StraightWalkable(const Vector3& a, const Vector3& b) const;

        std::vector<Cell> cells;
        int width = 0;
        int depth = 0;
        float cellSize = 0.4f;
        float maxStep = 0.4f;
        Vector3 origin = Vector3(0.0f, 0.0f, 0.0f);
        int walkableCount = 0;
        float buildMs = 0.0f;
        bool built = false;
    };
}
