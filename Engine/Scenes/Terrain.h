#pragma once

#include "../Math/Vector3.h"

#include <cstdint>
#include <string>
#include <vector>

class Texture;

namespace Vertex
{
    class Mesh;
    struct Model;

    /*
        TERRENO: uma grade de alturas (montanhas, vales, morros), com ate 4
        texturas pintadas por cima (grama, terra, pedra, areia) e buracos.

            Terrain& t = objeto.AddTerrain(129, 64.0f, 8.0f); // 129x129 pontos, 64 m, ate 8 m de altura
            t.GenerateHills(42, 0.6f);                        // morros aleatorios
            objeto.RebuildTerrainMesh();                      // atualiza a malha (e o colisor)
            float y = t.HeightAt(10.0f, -3.0f);               // altura num ponto (local)

        Pinceis (o editor usa; scripts tambem podem):

            Terrain::BrushSettings b;
            b.radius = 6.0f; b.strength = 5.0f; b.falloff = 0.6f;
            t.ApplyBrush(Terrain::Brush::Raise, x, z, b, dt);   // sobe um morro
            b.paintLayer = 2;
            t.ApplyBrush(Terrain::Brush::Paint, x, z, b, dt);   // pinta a camada 3

        O terreno fica centralizado no objeto: vai de -size/2 a +size/2 em
        X e Z. Alturas, pintura e buracos sao guardados no arquivo de cena.
    */
    struct Terrain
    {
        enum class Brush
        {
            Raise,    // subir
            Lower,    // descer
            Smooth,   // suavizar
            Flatten,  // nivelar (na altura de onde comecou)
            Noise,    // ruido: rugosidade natural
            Terrace,  // terracos: degraus
            Erode,    // erosao: o material escorre morro abaixo
            Hole,     // buraco (entrada de caverna); invertido tapa
            Paint,    // pinta uma camada de textura
            Ramp,     // rampa entre dois pontos (use ApplyRamp)
            Foliage   // planta folhagem (use PaintFoliage / EraseFoliage)
        };

        static constexpr int BrushCount = 11;
        static constexpr int MaxLayers = 8;

        // Formato do pincel tirado de uma imagem (claro = forte).
        struct BrushMask
        {
            int width = 0;
            int height = 0;
            std::vector<float> values;  // 0 a 1, linha 0 = topo

            bool IsValid() const { return width > 0 && height > 0 && values.size() == static_cast<size_t>(width * height); }
            void FromImage(const unsigned char* rgba, int imageWidth, int imageHeight);
            float Sample(float u, float v) const; // u, v de 0 a 1
        };

        struct BrushSettings
        {
            float radius = 4.0f;          // metros
            float strength = 4.0f;        // ~ metros por segundo
            float falloff = 0.5f;         // 0 = borda dura, 1 = bem suave
            bool square = false;          // pincel quadrado
            float rotation = 0.0f;        // graus (pincel quadrado ou com mascara)
            const BrushMask* mask = nullptr;

            float flattenTarget01 = 0.0f; // Nivelar: altura alvo (0 a 1 de maxHeight)
            float terraceStep = 1.0f;     // Terracos: altura de cada degrau (m)
            float noiseScale = 4.0f;      // Ruido: tamanho das ondulacoes (m)
            unsigned int noiseSeed = 7;
            int paintLayer = 0;           // Pintar: camada (0 a 3)
            bool invert = false;          // Ctrl: desce em vez de subir, tapa buraco, apaga a pintura
        };

        // Uma textura do chao. tiling = metros que a imagem cobre.
        struct Layer
        {
            std::string texture;
            Texture* textureRef = nullptr;    // carregada (nao e dona)
            std::string normalMap;            // relevo da camada (opcional)
            Texture* normalRef = nullptr;
            float normalStrength = 1.0f;
            float tiling = 8.0f;
            Vector3 tint = Vector3(1.0f, 1.0f, 1.0f);
        };

        // ---- Folhagem: grama, arvores, pedras... espalhadas com pincel ----
        enum class FoliageShape { Grass, Pine, Tree, Bush, Rock, Flower, Model };

        struct FoliageType
        {
            std::string name;
            FoliageShape shape = FoliageShape::Grass;
            std::string model;                 // FoliageShape::Model: arquivo do projeto
            const Model* modelRef = nullptr;   // carregado (nao e dono)
            std::vector<Texture*> partTextures;

            float density = 2.0f;              // plantas por metro quadrado (pincel e preencher)
            float minScale = 0.8f;
            float maxScale = 1.2f;
            float maxSlope = 40.0f;            // graus: mais inclinado que isso nao planta
            bool alignToSlope = false;         // deita junto com o chao (grama, pedras)
            bool wind = true;                  // balanca com o vento
            bool castShadows = true;
            bool collision = false;            // tronco solido (Jolt)
            float collisionRadius = 0.3f;
            float collisionHeight = 3.0f;
            Vector3 tint = Vector3(1.0f, 1.0f, 1.0f);
            float drawDistance = 150.0f;       // metros
            // LOD: depois daqui a planta vira um "impostor" (foto da planta
            // virada para a camera, com luz e sombra). 0 = sempre a malha.
            float impostorDistance = 0.0f;
        };

        struct FoliageInstance
        {
            float x = 0.0f;                    // local
            float z = 0.0f;
            float rotation = 0.0f;             // radianos (giro em Y)
            float scale = 1.0f;
            std::uint8_t type = 0;
        };

        int resolution = 129;      // pontos por lado (65, 129 ou 257)
        float size = 64.0f;        // metros por lado
        float maxHeight = 8.0f;    // altura maxima (metros)
        std::vector<float> heights; // 0 a 1 (vezes maxHeight), linha por linha (Z), coluna (X)

        std::vector<Layer> layers;            // 0 a 8 camadas pintadas
        std::vector<unsigned char> splat;     // 8 bytes por ponto: peso de cada camada (soma 255)
        float heightBlend = 0.35f;            // 0 = esfumaca; 1 = a pedra aparece entre as frestas
        bool antiTiling = true;               // quebra a repeticao das texturas de longe

        std::vector<FoliageType> foliageTypes;
        std::vector<FoliageInstance> foliage;
        unsigned int foliageVersion = 0;      // muda a cada mudanca (o renderer reconstroi)
        std::vector<unsigned char> holes;     // por quadradinho ((resolution-1)^2): 1 = buraco
        unsigned int splatVersion = 0;        // muda a cada pintura (o renderer reenvia)

        void Resize(int newResolution);   // mantem o desenho, reamostrando
        void Flatten(float value01 = 0.0f);

        // Morros com ruido (seed muda o desenho; roughness 0 a 1).
        void GenerateHills(unsigned int seed, float roughness = 0.5f, float scale = 1.0f);

        // A partir de uma imagem em tons de cinza (pixels RGBA, linha 0 = topo).
        void FromImage(const unsigned char* rgba, int width, int height);

        // Altura (metros) e normal num ponto LOCAL (x, z). Fora do terreno: borda.
        float HeightAt(float x, float z) const;
        Vector3 NormalAt(float x, float z) const;
        bool Contains(float x, float z) const;
        bool IsHole(float x, float z) const;

        // Pincel em coordenadas locais (dt = segundos deste frame).
        void ApplyBrush(Brush brush, float x, float z, const BrushSettings& settings, float deltaTime);

        // Forma antiga (so raio e forca).
        void ApplyBrush(Brush brush, float x, float z, float radius, float strength, float deltaTime, float flattenTarget01 = 0.0f);

        // Rampa reta de a ate b (x, altura em metros, z; locais), com largura em metros.
        void ApplyRamp(const Vector3& a, const Vector3& b, float width, float falloff = 0.5f);

        // Quanto o pincel age num ponto a (dx, dz) do centro: 0 a 1.
        static float BrushWeight(float dx, float dz, const BrushSettings& settings);

        // ---- Camadas ----
        int AddLayer(const std::string& texture = std::string(), float tiling = 8.0f);  // -1 se ja tem 4
        void RemoveLayer(int index);
        void EnsureSplat();                         // cria/ajusta o mapa de pintura
        void FillLayer(int index);                  // a camada cobre tudo
        // Peso (0 a 1) de cada camada num ponto local.
        void LayerWeights(float x, float z, float out[MaxLayers]) const;
        int DominantLayer(float x, float z) const;  // -1 sem camadas

        // Pinta sozinho: pedra nas encostas, areia nas partes baixas, neve no alto.
        struct AutoPaintRules
        {
            int baseLayer = 0;
            int slopeLayer = -1;  float slopeDegrees = 32.0f;
            int lowLayer = -1;    float lowHeight = 0.6f;     // metros
            int highLayer = -1;   float highHeight = 6.0f;    // metros
            float blend = 0.5f;                               // suavidade das transicoes
        };
        void AutoPaint(const AutoPaintRules& rules);

        // ---- Folhagem ----
        int AddFoliageType(FoliageShape shape, const std::string& model = std::string());  // ajustes de cada forma
        void RemoveFoliageType(int index);
        // Pincel: planta ate a densidade do tipo dentro do circulo (amount 0 a 1 por chamada).
        int PaintFoliage(int type, float x, float z, float radius, float amount, unsigned int seed);
        int EraseFoliage(int type, float x, float z, float radius);   // type -1 = todos
        // Planta no terreno todo (onlyLayer >= 0: so onde aquela camada domina).
        int FillFoliage(int type, int onlyLayer, unsigned int seed);
        void ClearFoliage(int type);                                  // -1 = tudo
        size_t FoliageCount(int type) const;
        bool CanPlantAt(const FoliageType& type, float x, float z) const;
        std::string EncodeFoliage() const;
        bool DecodeFoliage(const std::string& text);
        void TouchFoliage();
        static const char* FoliageShapeName(FoliageShape shape);

        // Gera a malha (vertices com normal e UV 0..1 no terreno todo).
        void BuildMesh(Mesh& mesh) const;

        // Texto compacto (base64) para o arquivo de cena.
        std::string EncodeHeights() const;
        bool DecodeHeights(const std::string& text);
        std::string EncodeSplat() const;            // 4 canais se ate 4 camadas (compativel), senao 8
        bool DecodeSplat(const std::string& text);  // aceita 4 ou 8 canais
        std::string EncodeHoles() const;            // "" se nao ha buracos
        bool DecodeHoles(const std::string& text);
        bool HasHoles() const;

        float Sample(int x, int z) const;
        float Spacing() const;

        void TouchSplat();                          // marca a pintura como mudada
    };
}
