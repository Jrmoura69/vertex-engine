#include "MaterialDocument.h"

#include "Rendering/Material.h"
#include "Scenes/GameObject.h"
#include "Scenes/Scene.h"
#include "Scenes/SceneSerializer.h"

namespace VertexEditor
{
    namespace
    {
        const std::string EmptyLabel;
    }

    bool MaterialDocument::Open(const std::string& newPath, const std::string& text, Vertex::Material& working, Vertex::AssetProvider& assets)
    {
        if (newPath.empty() || !Vertex::SceneSerializer::LoadMaterialInto(working, text, assets, newPath))
        {
            return false;
        }

        path = newPath;
        savedText = Serialize(working);
        undoStack.clear();
        redoStack.clear();
        pending = false;
        return true;
    }

    void MaterialDocument::Close()
    {
        path.clear();
        savedText.clear();
        undoStack.clear();
        redoStack.clear();
        pending = false;
    }

    std::string MaterialDocument::Name() const
    {
        std::string name = path;
        const size_t slash = name.find_last_of("/\\");

        if (slash != std::string::npos)
        {
            name = name.substr(slash + 1);
        }

        const size_t dot = name.rfind('.');
        return dot == std::string::npos ? name : name.substr(0, dot);
    }

    std::string MaterialDocument::Serialize(const Vertex::Material& working)
    {
        return Vertex::SceneSerializer::SaveMaterialToString(working);
    }

    bool MaterialDocument::IsDirty(const Vertex::Material& working) const
    {
        return IsOpen() && Serialize(working) != savedText;
    }

    void MaterialDocument::MarkSaved(const Vertex::Material& working)
    {
        savedText = Serialize(working);
    }

    void MaterialDocument::BeginEdit(const Vertex::Material& working, const std::string& label)
    {
        if (!IsOpen())
        {
            return;
        }

        pendingEntry = Entry{ label, Serialize(working) };
        pending = true;
    }

    bool MaterialDocument::CommitEdit(const Vertex::Material& working)
    {
        if (!pending)
        {
            return false;
        }

        pending = false;

        if (Serialize(working) == pendingEntry.text)
        {
            return false;   // clicou e nao mudou nada
        }

        undoStack.push_back(std::move(pendingEntry));
        redoStack.clear();

        if (undoStack.size() > MaxUndo)
        {
            undoStack.erase(undoStack.begin());
        }

        return true;
    }

    const std::string& MaterialDocument::UndoLabel() const
    {
        return undoStack.empty() ? EmptyLabel : undoStack.back().label;
    }

    const std::string& MaterialDocument::RedoLabel() const
    {
        return redoStack.empty() ? EmptyLabel : redoStack.back().label;
    }

    bool MaterialDocument::Restore(const std::string& text, Vertex::Material& working, Vertex::AssetProvider& assets)
    {
        return Vertex::SceneSerializer::LoadMaterialInto(working, text, assets, path);
    }

    bool MaterialDocument::Undo(Vertex::Material& working, Vertex::AssetProvider& assets)
    {
        if (undoStack.empty())
        {
            return false;
        }

        Entry entry = std::move(undoStack.back());
        undoStack.pop_back();
        redoStack.push_back(Entry{ entry.label, Serialize(working) });
        pending = false;
        return Restore(entry.text, working, assets);
    }

    bool MaterialDocument::Redo(Vertex::Material& working, Vertex::AssetProvider& assets)
    {
        if (redoStack.empty())
        {
            return false;
        }

        Entry entry = std::move(redoStack.back());
        redoStack.pop_back();
        undoStack.push_back(Entry{ entry.label, Serialize(working) });
        pending = false;
        return Restore(entry.text, working, assets);
    }

    bool MaterialDocument::Revert(Vertex::Material& working, Vertex::AssetProvider& assets)
    {
        if (!IsOpen())
        {
            return false;
        }

        const std::string current = Serialize(working);

        if (current == savedText)
        {
            return false;
        }

        undoStack.push_back(Entry{ "Descartar mudanças", current });
        redoStack.clear();
        pending = false;
        return Restore(savedText, working, assets);
    }

    int CountMaterialUsers(const Vertex::Scene& scene, const std::string& path)
    {
        if (path.empty())
        {
            return 0;
        }

        int count = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && object->GetMaterial().GetAssetSource() == path)
            {
                ++count;
            }
        }

        return count;
    }

    int SyncMaterialUsers(Vertex::Scene& scene, const std::string& path, const Vertex::Material& source)
    {
        if (path.empty())
        {
            return 0;
        }

        int count = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (!object || object->GetMaterial().GetAssetSource() != path)
            {
                continue;
            }

            Vertex::Material& material = object->GetMaterial();
            Shader* shader = material.GetShader();
            material.CopyFrom(source);
            material.SetShader(shader);
            material.SetAssetSource(path);
            ++count;
        }

        return count;
    }

    int RelinkMaterialUsers(Vertex::Scene& scene, const std::string& oldPath, const std::string& newPath)
    {
        if (oldPath.empty() || oldPath == newPath)
        {
            return 0;
        }

        int count = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && object->GetMaterial().GetAssetSource() == oldPath)
            {
                object->GetMaterial().SetAssetSource(newPath);
                ++count;
            }
        }

        return count;
    }
}
