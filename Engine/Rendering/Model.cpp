#include "Model.h"

namespace Vertex
{
    bool Model::IsEmpty() const
    {
        return parts.empty();
    }

    Vector3 Model::GetCenter() const
    {
        return (boundsMin + boundsMax) * 0.5f;
    }

    Vector3 Model::GetSize() const
    {
        return boundsMax - boundsMin;
    }

    size_t Model::GetVertexCount() const
    {
        size_t count = 0;

        for (const ModelPart& part : parts)
        {
            count += part.mesh.GetVertexCount();
        }

        return count;
    }

    size_t Model::GetTriangleCount() const
    {
        size_t count = 0;

        for (const ModelPart& part : parts)
        {
            count += part.mesh.GetIndexCount() / 3;
        }

        return count;
    }
}
