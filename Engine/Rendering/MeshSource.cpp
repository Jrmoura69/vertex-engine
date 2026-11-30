#include "MeshSource.h"

#include <algorithm>

namespace Vertex
{
    MeshSource MeshSource::Cube()
    {
        MeshSource source;
        source.kind = Kind::Cube;
        return source;
    }

    MeshSource MeshSource::Plane(float size, float uvRepeat)
    {
        MeshSource source;
        source.kind = Kind::Plane;
        source.size = size;
        source.uvRepeat = uvRepeat;
        return source;
    }

    MeshSource MeshSource::Sphere(int segments, int rings)
    {
        MeshSource source;
        source.kind = Kind::Sphere;
        source.segments = segments;
        source.rings = rings;
        return source;
    }

    MeshSource MeshSource::Triangle()
    {
        MeshSource source;
        source.kind = Kind::Triangle;
        return source;
    }

    MeshSource MeshSource::FromModel(const std::string& path, const std::string& part, int index)
    {
        MeshSource source;
        source.kind = Kind::Model;
        source.modelPath = path;
        source.partName = part;
        source.partIndex = std::max(index, 0);
        return source;
    }

    MeshSource MeshSource::Cylinder(int segments)
    {
        MeshSource source;
        source.kind = Kind::Cylinder;
        source.segments = segments;
        return source;
    }

    MeshSource MeshSource::TerrainMesh()
    {
        MeshSource source;
        source.kind = Kind::Terrain;
        return source;
    }

    MeshSource MeshSource::WaterMesh()
    {
        MeshSource source;
        source.kind = Kind::Water;
        return source;
    }

    MeshSource MeshSource::Custom()
    {
        MeshSource source;
        source.kind = Kind::Custom;
        return source;
    }

    bool MeshSource::IsPrimitive() const
    {
        return kind == Kind::Cube || kind == Kind::Plane ||
               kind == Kind::Sphere || kind == Kind::Triangle || kind == Kind::Cylinder;
    }

    bool MeshSource::IsSaveable() const
    {
        return IsPrimitive() || kind == Kind::Model || kind == Kind::Terrain || kind == Kind::Water;
    }

    bool MeshSource::BuildPrimitive(Mesh& outMesh) const
    {
        switch (kind)
        {
        case Kind::Cube:     outMesh = Mesh::CreateCube(); return true;
        case Kind::Plane:    outMesh = Mesh::CreatePlane(size, uvRepeat); return true;
        case Kind::Sphere:   outMesh = Mesh::CreateSphere(segments, rings); return true;
        case Kind::Triangle: outMesh = Mesh::CreateTriangle(); return true;
        case Kind::Cylinder: outMesh = Mesh::CreateCylinder(segments); return true;
        default:             return false;
        }
    }

    const char* MeshSource::PrimitiveName() const
    {
        switch (kind)
        {
        case Kind::Cube:     return "cube";
        case Kind::Plane:    return "plane";
        case Kind::Sphere:   return "sphere";
        case Kind::Triangle: return "triangle";
        case Kind::Cylinder: return "cylinder";
        default:             return "";
        }
    }

    bool MeshSource::PrimitiveFromName(const std::string& name, Kind& outKind)
    {
        if (name == "cube")     { outKind = Kind::Cube; return true; }
        if (name == "plane")    { outKind = Kind::Plane; return true; }
        if (name == "cylinder") { outKind = Kind::Cylinder; return true; }
        if (name == "sphere")   { outKind = Kind::Sphere; return true; }
        if (name == "triangle") { outKind = Kind::Triangle; return true; }

        return false;
    }
}
