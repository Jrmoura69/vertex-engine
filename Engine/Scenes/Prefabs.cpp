#include "Scenes/Prefabs.h"
#include "Scenes/Scene.h"
#include "Scenes/GameObject.h"
#include <json.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <unordered_map>

namespace Vertex
{
    namespace
    {
        using Json = nlohmann::json;

        // Campos que dizem ONDE o objeto esta, nao O QUE ele e.
        const char* const LinkFields[] = { "id", "parent", "prefab", "prefabNode", "overrides" };

        // Da raiz: sempre da copia.
        const char* const RootOwnFields[] = { "name", "transform.position", "transform.rotation", "active" };

        // Mesma ordem que o SceneSerializer usa para salvar (raiz primeiro,
        // depois os descendentes na ordem da cena).
        std::vector<GameObject*> Subtree(Scene& scene, GameObject& root)
        {
            std::vector<GameObject*> list{ &root };

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                GameObject* object = scene.GetGameObject(i);

                if (!object || object == &root)
                {
                    continue;
                }

                for (GameObject* o = object->GetParent(); o; o = o->GetParent())
                {
                    if (o == &root)
                    {
                        list.push_back(object);
                        break;
                    }
                }
            }

            return list;
        }

        bool ParseObjects(const std::string& text, Json& out)
        {
            out = Json::parse(text, nullptr, false);

            if (out.is_discarded() || !out.is_object() || !out.contains("objects") || !out["objects"].is_array() || out["objects"].empty())
            {
                return false;
            }

            return true;
        }

        Json Content(const Json& entry)
        {
            Json copy = entry;

            for (const char* field : LinkFields)
            {
                copy.erase(field);
            }

            return copy;
        }

        bool SameValue(const Json& a, const Json& b)
        {
            if (a.is_number() && b.is_number())
            {
                return std::fabs(a.get<double>() - b.get<double>()) <= 1e-4 * std::max(1.0, std::fabs(a.get<double>()));
            }

            if (a.is_array() && b.is_array())
            {
                if (a.size() != b.size()) return false;
                for (size_t i = 0; i < a.size(); ++i) if (!SameValue(a[i], b[i])) return false;
                return true;
            }

            if (a.is_object() && b.is_object())
            {
                if (a.size() != b.size()) return false;
                for (auto it = a.begin(); it != a.end(); ++it)
                {
                    if (!b.contains(it.key()) || !SameValue(it.value(), b[it.key()])) return false;
                }
                return true;
            }

            return a == b;
        }

        // Campos (folhas) diferentes entre a e b. Listas contam como uma folha.
        void Diff(const Json& a, const Json& b, const std::string& prefix, std::vector<std::string>& out)
        {
            std::set<std::string> keys;
            if (a.is_object()) for (auto it = a.begin(); it != a.end(); ++it) keys.insert(it.key());
            if (b.is_object()) for (auto it = b.begin(); it != b.end(); ++it) keys.insert(it.key());

            for (const std::string& key : keys)
            {
                const std::string path = prefix.empty() ? key : prefix + "." + key;
                const bool inA = a.is_object() && a.contains(key);
                const bool inB = b.is_object() && b.contains(key);

                if (inA && inB && a[key].is_object() && b[key].is_object())
                {
                    Diff(a[key], b[key], path, out);
                }
                else if (inA != inB || !SameValue(a[key], b[key]))
                {
                    out.push_back(path);
                }
            }
        }

        std::vector<std::string> SplitPath(const std::string& path)
        {
            std::vector<std::string> parts;
            size_t start = 0;

            while (start <= path.size())
            {
                const size_t dot = path.find('.', start);
                parts.push_back(path.substr(start, dot == std::string::npos ? std::string::npos : dot - start));
                if (dot == std::string::npos) break;
                start = dot + 1;
            }

            return parts;
        }

        const Json* Get(const Json& root, const std::vector<std::string>& parts)
        {
            const Json* node = &root;

            for (const std::string& part : parts)
            {
                if (!node->is_object() || !node->contains(part)) return nullptr;
                node = &(*node)[part];
            }

            return node;
        }

        // Copia o campo 'path' de 'from' para 'to' (ou apaga, se 'from' nao tiver).
        void CopyField(const Json& from, Json& to, const std::string& path)
        {
            const std::vector<std::string> parts = SplitPath(path);
            const Json* value = Get(from, parts);
            Json* node = &to;

            for (size_t i = 0; i + 1 < parts.size(); ++i)
            {
                if (!node->is_object())
                {
                    return;
                }

                if (!node->contains(parts[i]))
                {
                    if (!value) return;          // nada para apagar
                    (*node)[parts[i]] = Json::object();
                }

                node = &(*node)[parts[i]];
            }

            if (!node->is_object())
            {
                return;
            }

            if (value) (*node)[parts.back()] = *value;
            else node->erase(parts.back());
        }

        int MaxInt(const Json& objects, const char* key)
        {
            int best = 0;
            for (const Json& entry : objects)
            {
                if (entry.contains(key) && entry[key].is_number_integer()) best = std::max(best, entry[key].get<int>());
            }
            return best;
        }

        bool IsRootOwn(const std::string& path)
        {
            for (const char* field : RootOwnFields)
            {
                const size_t n = std::char_traits<char>::length(field);
                if (path.compare(0, n, field) == 0 && (path.size() == n || path[n] == '.')) return true;
            }
            return false;
        }
    }

    GameObject* Prefabs::FindInstanceRoot(GameObject& object)
    {
        for (GameObject* o = &object; o; o = o->GetParent())
        {
            if (!o->GetPrefabSource().empty()) return o;
        }
        return nullptr;
    }

    const GameObject* Prefabs::FindInstanceRoot(const GameObject& object)
    {
        for (const GameObject* o = &object; o; o = o->GetParent())
        {
            if (!o->GetPrefabSource().empty()) return o;
        }
        return nullptr;
    }

    std::vector<GameObject*> Prefabs::FindInstances(Scene& scene, const std::string& source)
    {
        std::vector<GameObject*> list;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            GameObject* object = scene.GetGameObject(i);
            if (object && object->GetPrefabSource() == source) list.push_back(object);
        }

        return list;
    }

    void Prefabs::AssignNodes(Scene& scene, GameObject& root)
    {
        const std::vector<GameObject*> list = Subtree(scene, root);
        std::set<unsigned int> used;
        unsigned int next = 1;

        for (GameObject* object : list) next = std::max(next, object->GetPrefabNode() + 1);

        for (GameObject* object : list)
        {
            const unsigned int node = object->GetPrefabNode();

            if (node == 0 || used.count(node))
            {
                object->SetPrefabNode(next++);
            }

            used.insert(object->GetPrefabNode());
        }
    }

    std::string Prefabs::MakePrefabText(Scene& scene, GameObject& root)
    {
        AssignNodes(scene, root);
        Json json = Json::parse(SceneSerializer::SavePrefabToString(scene, root), nullptr, false);

        if (json.is_discarded())
        {
            return std::string();
        }

        for (Json& entry : json["objects"])
        {
            entry.erase("prefab");
            entry.erase("overrides");
        }

        return json.dump(2) + "\n";
    }

    std::string Prefabs::ApplyText(Scene& scene, GameObject& instanceRoot, const std::string& currentPrefabText)
    {
        Json json = Json::parse(MakePrefabText(scene, instanceRoot), nullptr, false);
        Json current;

        if (json.is_discarded())
        {
            return std::string();
        }

        if (ParseObjects(currentPrefabText, current))
        {
            Json& root = json["objects"][0];
            const Json& old = current["objects"][0];

            for (const char* field : RootOwnFields)
            {
                CopyField(old, root, field);
            }
        }

        return json.dump(2) + "\n";
    }

    int Prefabs::RefreshOverrides(Scene& scene, GameObject& instanceRoot, const std::string& prefabText)
    {
        Json prefab;

        if (!ParseObjects(prefabText, prefab))
        {
            return CountOverrides(scene, instanceRoot);
        }

        std::unordered_map<unsigned int, const Json*> byNode;
        for (const Json& entry : prefab["objects"])
        {
            if (entry.contains("prefabNode") && entry["prefabNode"].is_number_integer()) byNode[entry["prefabNode"].get<unsigned int>()] = &entry;
        }

        const std::vector<GameObject*> list = Subtree(scene, instanceRoot);
        const Json instance = Json::parse(SceneSerializer::SavePrefabToString(scene, instanceRoot), nullptr, false);
        int count = 0;

        for (size_t i = 0; i < list.size() && i < instance["objects"].size(); ++i)
        {
            GameObject* object = list[i];
            const auto it = byNode.find(object->GetPrefabNode());

            if (object->GetPrefabNode() == 0 || it == byNode.end())
            {
                object->SetPrefabOverrides({});
                continue;
            }

            std::vector<std::string> fields;
            Diff(Content(instance["objects"][i]), Content(*it->second), "", fields);

            if (object == &instanceRoot)
            {
                fields.erase(std::remove_if(fields.begin(), fields.end(), IsRootOwn), fields.end());
            }

            count += static_cast<int>(fields.size());
            object->SetPrefabOverrides(std::move(fields));
        }

        return count;
    }

    int Prefabs::CountOverrides(const Scene& scene, const GameObject& instanceRoot)
    {
        int count = 0;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const GameObject* object = scene.GetGameObject(i);
            if (object && FindInstanceRoot(*object) == &instanceRoot) count += static_cast<int>(object->GetPrefabOverrides().size());
        }

        return count;
    }

    GameObject* Prefabs::Sync(Scene& scene, GameObject& instanceRoot, const std::string& prefabText, AssetProvider& assets)
    {
        Json prefab;

        if (!ParseObjects(prefabText, prefab))
        {
            std::cerr << "Prefab quebrado: a copia '" << instanceRoot.GetName() << "' ficou como estava.\n";
            return nullptr;
        }

        const std::string source = instanceRoot.GetPrefabSource();
        const Json instance = Json::parse(SceneSerializer::SavePrefabToString(scene, instanceRoot), nullptr, false);

        if (instance.is_discarded())
        {
            return nullptr;
        }

        // Copia, numero por numero.
        std::unordered_map<unsigned int, const Json*> instanceByNode;
        for (const Json& entry : instance["objects"])
        {
            if (entry.contains("prefabNode") && entry["prefabNode"].is_number_integer()) instanceByNode[entry["prefabNode"].get<unsigned int>()] = &entry;
        }

        Json merged = Json::array();
        std::unordered_map<int, int> idFromInstance;   // id na copia -> id no resultado
        std::set<unsigned int> prefabNodes;
        const int rootId = prefab["objects"][0].value("id", 1);

        for (const Json& original : prefab["objects"])
        {
            Json entry = original;
            entry.erase("prefab");
            entry.erase("overrides");
            const unsigned int node = entry.value("prefabNode", 0u);
            prefabNodes.insert(node);
            const auto it = instanceByNode.find(node);
            const bool isRoot = entry.value("id", 0) == rootId;

            if (it != instanceByNode.end())
            {
                const Json& mine = *it->second;
                idFromInstance[mine.value("id", 0)] = entry.value("id", 0);
                std::vector<std::string> overrides;

                if (mine.contains("overrides") && mine["overrides"].is_array())
                {
                    for (const Json& field : mine["overrides"]) if (field.is_string()) overrides.push_back(field.get<std::string>());
                }

                for (const std::string& field : overrides) CopyField(mine, entry, field);
                if (!overrides.empty()) entry["overrides"] = overrides;

                if (isRoot)
                {
                    for (const char* field : RootOwnFields) CopyField(mine, entry, field);
                }
            }

            if (isRoot)
            {
                entry.erase("parent");
                entry["prefab"] = source;
            }

            merged.push_back(std::move(entry));
        }

        // Objetos acrescentados na copia (sem numero, ou com numero que saiu do prefab
        // mas tem filho acrescentado: os removidos saem, os filhos vao para a raiz).
        int nextId = std::max(MaxInt(prefab["objects"], "id"), 0) + 1;
        std::vector<const Json*> extras;

        for (const Json& entry : instance["objects"])
        {
            if (entry.value("prefabNode", 0u) == 0)
            {
                idFromInstance[entry.value("id", 0)] = nextId++;
                extras.push_back(&entry);
            }
        }

        for (const Json* original : extras)
        {
            Json entry = *original;
            const int parent = entry.value("parent", 0);
            const auto it = idFromInstance.find(parent);
            entry["id"] = idFromInstance[original->value("id", 0)];
            entry["parent"] = it != idFromInstance.end() ? it->second : rootId;
            merged.push_back(std::move(entry));
        }

        Json text = Json::object();
        text["format"] = "vertex-prefab";
        text["version"] = SceneSerializer::FormatVersion;   // em memoria (nao vai para arquivo)
        text["objects"] = std::move(merged);

        GameObject* fresh = SceneSerializer::InstantiatePrefabFromString(scene, text.dump(), assets, source);

        if (!fresh)
        {
            return nullptr;
        }

        // No mesmo lugar da hierarquia.
        fresh->SetParent(instanceRoot.GetParent());
        const int index = scene.IndexOf(&instanceRoot);
        scene.DestroyGameObject(&instanceRoot);

        if (index >= 0)
        {
            scene.MoveGameObject(fresh, static_cast<size_t>(index));
        }

        return fresh;
    }

    GameObject* Prefabs::Revert(Scene& scene, GameObject& instanceRoot, const std::string& prefabText, AssetProvider& assets)
    {
        for (GameObject* object : Subtree(scene, instanceRoot))
        {
            object->SetPrefabOverrides({});
        }

        return Sync(scene, instanceRoot, prefabText, assets);
    }

    void Prefabs::Unlink(Scene& scene, GameObject& instanceRoot)
    {
        for (GameObject* object : Subtree(scene, instanceRoot))
        {
            object->SetPrefabSource(std::string());
            object->SetPrefabNode(0);
            object->SetPrefabOverrides({});
        }
    }

    std::vector<std::string> Prefabs::DiffFields(const std::string& jsonA, const std::string& jsonB)
    {
        std::vector<std::string> out;
        const Json a = Json::parse(jsonA, nullptr, false);
        const Json b = Json::parse(jsonB, nullptr, false);
        if (!a.is_discarded() && !b.is_discarded()) Diff(a, b, "", out);
        return out;
    }
}
