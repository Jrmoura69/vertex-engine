#pragma once

#include "Mesh.h"

#include <string>

namespace Vertex
{
    /*
        De ONDE veio a malha de um objeto. E isto que vai para o arquivo
        de cena (os vertices em si nao sao salvos):

            Cube / Plane / Sphere / Triangle  -> recriada pelo codigo
            Model                             -> parte de um .obj/.gltf/.glb
            Custom                            -> montada a mao no codigo:
                                                 NAO pode ser salva

            objeto.SetPrimitive(MeshSource::Plane(24.0f));
            objeto.SetPrimitive(MeshSource::Sphere(48, 24));
    */
    struct MeshSource
    {
        enum class Kind
        {
            None,
            Custom,
            Cube,
            Plane,
            Sphere,
            Triangle,
            Model,
            Cylinder,
            Terrain,    // gerada pelo componente Terreno (alturas no arquivo de cena)
            Water       // gerada pelo componente Agua
        };

        Kind kind = Kind::None;

        // Plane
        float size = 10.0f;
        float uvRepeat = 1.0f;

        // Sphere
        int segments = 32;
        int rings = 16;

        // Model
        std::string modelPath;
        std::string partName;
        int partIndex = 0;

        static MeshSource Cube();
        static MeshSource Plane(float size = 10.0f, float uvRepeat = 1.0f);
        static MeshSource Sphere(int segments = 32, int rings = 16);
        static MeshSource Triangle();
        static MeshSource Cylinder(int segments = 32);
        static MeshSource TerrainMesh();
        static MeshSource WaterMesh();
        static MeshSource FromModel(const std::string& path, const std::string& part, int index = 0);
        static MeshSource Custom();

        bool IsPrimitive() const;

        // Pode ir para um arquivo de cena?
        bool IsSaveable() const;

        // Monta a malha de uma primitiva. false para Model/Custom/None.
        bool BuildPrimitive(Mesh& outMesh) const;

        // "cube", "plane", "sphere", "triangle" (ou "" se nao for primitiva).
        const char* PrimitiveName() const;

        static bool PrimitiveFromName(const std::string& name, Kind& outKind);
    };
}
