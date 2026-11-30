#include "SceneSerializer.h"

#include "Scene.h"
#include "GameObject.h"

#include "../Core/FileSystem.h"
#include "../Rendering/Model.h"
#include "../Rendering/Texture.h"

#include <json.hpp>

#include "../Core/FileVersion.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_map>
#include <unordered_set>

namespace Vertex
{
    namespace
    {
        // ordered_json: as chaves saem na ordem em que foram escritas
        // ("id" e "name" primeiro), o que deixa o arquivo legivel.
        using Json = nlohmann::ordered_json;

        using SceneSerializer::FormatVersion;

        constexpr const char* SceneFormat = "vertex-scene";
        constexpr const char* PrefabFormat = "vertex-prefab";

        // ------------------------------------------------------------
        // Escrita
        // ------------------------------------------------------------

        // Como o dump(2) da biblioteca, mas listas simples ([x, y, z],
        // nomes de comportamentos) ficam numa linha so: o arquivo fica
        // bem mais curto e facil de ler no Bloco de Notas.
        void Pretty(const Json& value, std::string& out, int depth)
        {
            const std::string pad(static_cast<size_t>(depth) * 2, ' ');
            const std::string inner(static_cast<size_t>(depth + 1) * 2, ' ');

            if (value.is_object())
            {
                if (value.empty())
                {
                    out += "{}";
                    return;
                }

                out += "{\n";
                bool first = true;

                for (auto it = value.begin(); it != value.end(); ++it)
                {
                    if (!first)
                    {
                        out += ",\n";
                    }

                    first = false;
                    out += inner + Json(it.key()).dump() + ": ";
                    Pretty(it.value(), out, depth + 1);
                }

                out += "\n" + pad + "}";
                return;
            }

            if (value.is_array())
            {
                const bool simple = std::none_of(value.begin(), value.end(),
                    [](const Json& item) { return item.is_object() || item.is_array(); });

                if (simple)
                {
                    out += "[";

                    for (size_t i = 0; i < value.size(); ++i)
                    {
                        out += (i > 0 ? ", " : "") + value[i].dump();
                    }

                    out += "]";
                    return;
                }

                out += "[\n";

                for (size_t i = 0; i < value.size(); ++i)
                {
                    out += (i > 0 ? ",\n" : "") + inner;
                    Pretty(value[i], out, depth + 1);
                }

                out += "\n" + pad + "]";
                return;
            }

            out += value.dump();
        }

        std::string ToText(const Json& value)
        {
            std::string out;
            Pretty(value, out, 0);
            return out + "\n";
        }

        // Arredonda para 5 casas: evita "0.30000001192092896" no arquivo
        // e faz salvar -> abrir -> salvar gerar exatamente o mesmo texto.
        double Num(float value)
        {
            double rounded = std::round(static_cast<double>(value) * 100000.0) / 100000.0;

            if (rounded == 0.0)
            {
                rounded = 0.0; // sem "-0"
            }

            return rounded;
        }

        Json Vec(const Vector3& v)
        {
            return Json::array({ Num(v.x), Num(v.y), Num(v.z) });
        }

        Vector3 ToDegrees(const Vector3& radians)
        {
            return Vector3(Degrees(radians.x), Degrees(radians.y), Degrees(radians.z));
        }

        Vector3 ToRadians(const Vector3& degrees)
        {
            return Vector3(Radians(degrees.x), Radians(degrees.y), Radians(degrees.z));
        }

        bool IsZero(const Vector3& v)
        {
            return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f;
        }

        const char* BodyTypeName(BodyType type)
        {
            switch (type)
            {
            case BodyType::Dynamic:   return "dynamic";
            case BodyType::Kinematic: return "kinematic";
            case BodyType::Character: return "character";
            default:                  return "static";
            }
        }

        // Detalhes do material: so o que difere do padrao vai para o arquivo.
        void SaveSurface(const MaterialSurface& surface, Json& m);

        // withAsset: grava tambem o .vmat de origem (so na cena, nao no proprio .vmat).
        Json MaterialJson(const Material& material, bool withAsset = false)
        {
            Json m;

            if (withAsset && !material.GetAssetSource().empty())
            {
                m["asset"] = material.GetAssetSource();
            }

            m["color"] = Vec(material.GetBaseColor());
            m["metallic"] = Num(material.GetMetallic());
            m["roughness"] = Num(material.GetRoughness());

            if (!material.GetTextureSource().empty())
            {
                m["texture"] = material.GetTextureSource();
            }

            SaveSurface(material.GetSurface(), m);
            return m;
        }

        void SaveSurface(const MaterialSurface& surface, Json& m)
        {
            const MaterialSurface defaults;

            if (surface.normalMap.IsSet())
            {
                m["normalMap"] = surface.normalMap.source;
                if (surface.normalStrength != 1.0f) m["normalStrength"] = Num(surface.normalStrength);
            }

            if (surface.metalRoughMap.IsSet()) m["metalRoughMap"] = surface.metalRoughMap.source;
            if (surface.emissionMap.IsSet()) m["emissionMap"] = surface.emissionMap.source;
            if (!IsZero(surface.emissionColor)) m["emission"] = Vec(surface.emissionColor);
            if (surface.emissionStrength != defaults.emissionStrength) m["emissionStrength"] = Num(surface.emissionStrength);

            if (surface.alphaMode != AlphaMode::Opaque)
            {
                m["alphaMode"] = surface.alphaMode == AlphaMode::Cutout ? "cutout" : "blend";
            }

            if (surface.opacity != 1.0f) m["opacity"] = Num(surface.opacity);
            if (surface.alphaCutoff != defaults.alphaCutoff) m["alphaCutoff"] = Num(surface.alphaCutoff);
            if (surface.doubleSided) m["doubleSided"] = true;
            if (surface.tilingU != 1.0f || surface.tilingV != 1.0f) m["tiling"] = Json::array({ Num(surface.tilingU), Num(surface.tilingV) });
        }

        const char* BlendName(ParticleBlend blend)
        {
            return blend == ParticleBlend::Alpha ? "alpha" : "additive";
        }

        Json SaveParticles(const ParticleSettings& p)
        {
            Json j;
            j["playOnStart"] = p.playOnStart;
            j["loop"] = p.loop;
            j["duration"] = Num(p.duration);
            j["rate"] = Num(p.rate);
            j["burst"] = p.burst;
            j["maxParticles"] = p.maxParticles;
            j["lifetime"] = Json::array({ Num(p.lifetimeMin), Num(p.lifetimeMax) });
            j["speed"] = Json::array({ Num(p.speedMin), Num(p.speedMax) });
            j["direction"] = Vec(p.direction);
            j["spread"] = Num(p.spread);
            j["emitRadius"] = Num(p.emitRadius);
            j["gravity"] = Vec(p.gravity);
            j["drag"] = Num(p.drag);
            j["size"] = Json::array({ Num(p.startSize), Num(p.endSize) });
            j["startColor"] = Vec(p.startColor);
            j["endColor"] = Vec(p.endColor);
            j["alpha"] = Json::array({ Num(p.startAlpha), Num(p.endAlpha) });
            j["brightness"] = Num(p.brightness);
            j["spin"] = Num(p.spin);
            j["stretch"] = Num(p.stretch);
            j["blend"] = BlendName(p.blend);
            j["worldSpace"] = p.worldSpace;

            if (!p.texturePath.empty())
            {
                j["texture"] = p.texturePath;
            }

            return j;
        }

        const char* JointTypeName(JointType type)
        {
            switch (type)
            {
            case JointType::Fixed:    return "fixed";
            case JointType::Point:    return "point";
            case JointType::Distance: return "distance";
            case JointType::Spring:   return "spring";
            case JointType::Slider:   return "slider";
            default:                  return "hinge";
            }
        }

        Json SaveJoint(const JointSettings& j)
        {
            Json json;
            json["type"] = JointTypeName(j.type);
            if (!j.target.empty()) json["target"] = j.target;
            json["anchor"] = Vec(j.anchor);
            if (!IsZero(j.targetAnchor)) json["targetAnchor"] = Vec(j.targetAnchor);
            json["axis"] = Vec(j.axis);

            if (j.limits)
            {
                json["limits"] = Json::array({ Num(j.minLimit), Num(j.maxLimit) });
            }

            if (j.type == JointType::Distance || j.type == JointType::Spring)
            {
                json["minDistance"] = Num(j.minDistance);
                json["maxDistance"] = Num(j.maxDistance);
            }

            if (j.type == JointType::Spring)
            {
                json["springFrequency"] = Num(j.springFrequency);
                json["springDamping"] = Num(j.springDamping);
            }

            if (j.motor)
            {
                json["motor"] = { { "speed", Num(j.motorSpeed) }, { "force", Num(j.motorForce) } };
            }

            return json;
        }

        Json SaveVehicle(const VehicleSettings& v)
        {
            Json json;
            json["wheelRadius"] = Num(v.wheelRadius);
            json["wheelWidth"] = Num(v.wheelWidth);
            json["suspensionLength"] = Num(v.suspensionLength);
            json["suspensionFrequency"] = Num(v.suspensionFrequency);
            json["suspensionDamping"] = Num(v.suspensionDamping);
            json["engineTorque"] = Num(v.engineTorque);
            json["maxRpm"] = Num(v.maxRpm);
            json["maxSteerAngle"] = Num(v.maxSteerAngle);
            json["brakeTorque"] = Num(v.brakeTorque);
            json["fourWheelDrive"] = v.fourWheelDrive;

            if (!v.wheelPositions.empty())
            {
                Json positions = Json::array();
                for (const Vector3& p : v.wheelPositions) positions.push_back(Vec(p));
                json["wheelPositions"] = positions;
            }

            if (!v.wheelObjects.empty())
            {
                json["wheelObjects"] = v.wheelObjects;
            }

            return json;
        }

        Json SaveObject(const GameObject& object, int id, int parentId, int& customMeshes)
        {
            Json j;
            j["id"] = id;
            j["name"] = object.GetName();

            if (parentId != 0)
            {
                j["parent"] = parentId;
            }

            if (!object.IsActive())
            {
                j["active"] = false;
            }

            if (object.IsLocked())
            {
                j["locked"] = true;
            }

            if (object.HasUIScreen())
            {
                j["uiScreen"] = object.GetUIScreen();
            }

            if (!object.GetPrefabSource().empty())
            {
                j["prefab"] = object.GetPrefabSource();
            }

            if (object.GetPrefabNode() != 0)
            {
                j["prefabNode"] = object.GetPrefabNode();
            }

            if (!object.GetPrefabOverrides().empty())
            {
                j["overrides"] = object.GetPrefabOverrides();
            }

            const Transform& transform = object.GetTransform();

            j["transform"] = {
                { "position", Vec(transform.position) },
                { "rotation", Vec(ToDegrees(transform.rotation)) },
                { "scale", Vec(transform.scale) }
            };

            // ---- Malha ----
            const MeshSource& source = object.GetMeshSource();

            if (source.IsPrimitive())
            {
                Json mesh;
                mesh["primitive"] = source.PrimitiveName();

                if (source.kind == MeshSource::Kind::Plane)
                {
                    mesh["size"] = Num(source.size);
                    mesh["uvRepeat"] = Num(source.uvRepeat);
                }
                else if (source.kind == MeshSource::Kind::Sphere)
                {
                    mesh["segments"] = source.segments;
                    mesh["rings"] = source.rings;
                }
                else if (source.kind == MeshSource::Kind::Cylinder)
                {
                    mesh["segments"] = source.segments;
                }

                j["mesh"] = mesh;
            }
            else if (source.kind == MeshSource::Kind::Model)
            {
                j["mesh"] = {
                    { "model", source.modelPath },
                    { "part", source.partName },
                    { "partIndex", source.partIndex }
                };
            }
            else if (source.kind == MeshSource::Kind::Terrain)
            {
                // A malha volta a ser gerada pelas alturas ("terrain", abaixo).
            }
            else if (source.kind == MeshSource::Kind::Water)
            {
                // A malha volta a ser gerada pelo componente ("water", abaixo).
            }
            else if (object.HasMesh())
            {
                ++customMeshes;
            }

            // ---- Material (so para quem tem malha) ----
            if (object.HasMesh() || source.IsSaveable())
            {
                j["material"] = MaterialJson(object.GetMaterial(), true);

                if (!object.GetCastShadows())
                {
                    j["castShadows"] = false;
                }
            }

            if (!IsZero(object.GetRotationSpeed()))
            {
                j["rotationSpeed"] = Vec(ToDegrees(object.GetRotationSpeed()));
            }

            // ---- Colisor e corpo ----
            const Collider& collider = object.GetCollider();
            const RigidBody& body = object.GetBody();

            if (collider.shape != ColliderShape::None)
            {
                Json c;

                if (collider.shape == ColliderShape::Sphere)
                {
                    c["shape"] = "sphere";
                    c["radius"] = Num(collider.radius);
                }
                else if (collider.shape == ColliderShape::Capsule || collider.shape == ColliderShape::Cylinder)
                {
                    c["shape"] = collider.shape == ColliderShape::Capsule ? "capsule" : "cylinder";
                    c["radius"] = Num(collider.radius);
                    c["halfHeight"] = Num(collider.halfHeight);
                }
                else if (collider.shape == ColliderShape::Mesh)
                {
                    c["shape"] = "mesh";
                }
                else
                {
                    c["shape"] = "box";
                    c["halfExtents"] = Vec(collider.halfExtents);
                }

                if (!IsZero(collider.offset))
                {
                    c["offset"] = Vec(collider.offset);
                }

                if (collider.isTrigger)
                {
                    c["trigger"] = true;
                }

                j["collider"] = c;
            }

            if (collider.shape != ColliderShape::None || body.type != BodyType::Static)
            {
                Json b;
                b["type"] = BodyTypeName(body.type);
                b["mass"] = Num(body.mass);
                b["restitution"] = Num(body.restitution);
                b["friction"] = Num(body.friction);

                if (body.gravityScale != 1.0f) b["gravityScale"] = Num(body.gravityScale);
                if (body.linearDamping != 0.0f) b["linearDamping"] = Num(body.linearDamping);
                if (body.freezeRotation) b["freezeRotation"] = true;

                if (body.type == BodyType::Character)
                {
                    b["stepHeight"] = Num(body.stepHeight);
                    b["maxSlope"] = Num(body.maxSlope);
                }
                if (!IsZero(body.velocity)) b["velocity"] = Vec(body.velocity);
                if (!IsZero(body.angularVelocity)) b["angularVelocity"] = Vec(body.angularVelocity);

                j["body"] = b;
            }

            // ---- Luz ----
            if (object.HasLight())
            {
                const Light& light = object.GetLight();
                Json l;
                l["type"] = light.type == LightType::Spot ? "spot" : "point";
                l["color"] = Vec(light.color);
                l["intensity"] = Num(light.intensity);
                l["range"] = Num(light.range);

                if (light.type == LightType::Spot)
                {
                    l["innerAngle"] = Num(light.innerAngle);
                    l["outerAngle"] = Num(light.outerAngle);
                }

                if (!light.enabled)
                {
                    l["enabled"] = false;
                }

                if (light.castShadows)
                {
                    l["castShadows"] = true;
                }

                j["light"] = l;
            }

            // ---- Sonda de luz e LOD ----
            if (object.HasLightProbe())
            {
                const LightProbe& probe = object.GetLightProbe();
                Json p;
                p["radius"] = Num(probe.radius);
                p["intensity"] = Num(probe.intensity);
                p["reflections"] = probe.reflections;
                if (probe.baked)
                {
                    Json sh = Json::array();
                    for (const Vector3& c : probe.sh) sh.push_back(Vec(c));
                    p["sh"] = sh;
                }
                j["lightProbe"] = p;
            }

            if (!object.GetReactions().empty())
            {
                Json list = Json::array();

                for (const Reaction& reaction : object.GetReactions())
                {
                    Json r;
                    r["when"] = reaction.when;
                    if (!reaction.values.empty()) r["values"] = reaction.values;
                    if (reaction.once) r["once"] = true;
                    if (!reaction.enabled) r["enabled"] = false;
                    Json steps = Json::array();
                    for (const ReactionStep& step : reaction.steps)
                    {
                        Json st;
                        st["type"] = step.type;
                        if (!step.values.empty()) st["values"] = step.values;
                        steps.push_back(st);
                    }
                    r["do"] = steps;
                    list.push_back(r);
                }

                j["reactions"] = list;
            }

            if (!object.GetTimelines().empty())
            {
                Json list = Json::array();

                for (const Timeline& timeline : object.GetTimelines())
                {
                    Json t;
                    t["name"] = timeline.name;
                    t["length"] = Num(timeline.length);
                    if (timeline.loop) t["loop"] = true;
                    if (timeline.playOnStart) t["playOnStart"] = true;
                    if (timeline.speed != 1.0f) t["speed"] = Num(timeline.speed);
                    Json tracks = Json::array();

                    for (const TimelineTrack& track : timeline.tracks)
                    {
                        Json tr;
                        if (!track.target.empty()) tr["target"] = track.target;
                        tr["property"] = TimelineEval::PropertyId(track.property);
                        if (!track.enabled) tr["enabled"] = false;
                        Json keys = Json::array();

                        for (const TimelineKey& key : track.keys)
                        {
                            Json k;
                            k["t"] = Num(key.time);
                            k["v"] = Vec(key.value);
                            if (!key.text.empty()) k["text"] = key.text;
                            if (key.ease != Ease::Smooth) k["ease"] = Easing::Id(key.ease);
                            keys.push_back(k);
                        }

                        tr["keys"] = keys;
                        tracks.push_back(tr);
                    }

                    t["tracks"] = tracks;
                    list.push_back(t);
                }

                j["timelines"] = list;
            }

            if (object.GetLod().enabled)
            {
                const LodSettings& lod = object.GetLod();
                j["lod"] = { { "distance1", Num(lod.distance1) }, { "distance2", Num(lod.distance2) }, { "quality1", Num(lod.quality1) },
                             { "quality2", Num(lod.quality2) }, { "cullDistance", Num(lod.cullDistance) } };
            }

            // ---- Junta e veiculo ----
            if (object.HasJoint())
            {
                j["joint"] = SaveJoint(object.GetJoint());
            }

            if (object.HasVehicle())
            {
                j["vehicle"] = SaveVehicle(object.GetVehicle());
            }

            // ---- Vida e agente de navegacao ----
            if (object.HasHealth())
            {
                const HealthSettings& h = object.GetHealth();
                j["health"] = {
                    { "max", Num(h.maxHealth) },
                    { "invulnerable", Num(h.invulnerableTime) },
                    { "regeneration", Num(h.regeneration) },
                    { "team", h.team },
                    { "destroyOnDeath", h.destroyOnDeath },
                    { "destroyDelay", Num(h.destroyDelay) }
                };
            }

            if (object.HasNavAgent())
            {
                const NavAgentSettings& a = object.GetNavAgent();
                j["navAgent"] = {
                    { "speed", Num(a.speed) },
                    { "turnSpeed", Num(a.turnSpeed) },
                    { "stoppingDistance", Num(a.stoppingDistance) },
                    { "rotate", a.rotate }
                };
            }

            // ---- Terreno ----
            if (object.HasTerrain())
            {
                const Terrain& terrain = object.GetTerrain();
                j["terrain"] = {
                    { "resolution", terrain.resolution },
                    { "size", Num(terrain.size) },
                    { "maxHeight", Num(terrain.maxHeight) },
                    { "heights", terrain.EncodeHeights() }
                };

                // Camadas pintadas (texturas) e buracos.
                if (!terrain.layers.empty())
                {
                    Json layers = Json::array();

                    for (const Terrain::Layer& layer : terrain.layers)
                    {
                        Json l = { { "tiling", Num(layer.tiling) } };
                        if (!layer.texture.empty()) l["texture"] = layer.texture;
                        if (!(layer.tint == Vector3(1.0f, 1.0f, 1.0f))) l["tint"] = Vec(layer.tint);
                        if (!layer.normalMap.empty()) l["normal"] = layer.normalMap;
                        if (layer.normalStrength != 1.0f) l["normalStrength"] = Num(layer.normalStrength);
                        layers.push_back(l);
                    }

                    j["terrain"]["layers"] = layers;
                    const std::string splat = terrain.EncodeSplat();
                    if (!splat.empty()) j["terrain"]["splat"] = splat;
                    j["terrain"]["heightBlend"] = Num(terrain.heightBlend);
                    if (!terrain.antiTiling) j["terrain"]["antiTiling"] = false;
                }

                // Folhagem: tipos (como desenhar) e plantas (onde).
                if (!terrain.foliageTypes.empty())
                {
                    Json types = Json::array();

                    for (const Terrain::FoliageType& type : terrain.foliageTypes)
                    {
                        Json t = {
                            { "name", type.name },
                            { "shape", static_cast<int>(type.shape) },
                            { "density", Num(type.density) },
                            { "minScale", Num(type.minScale) },
                            { "maxScale", Num(type.maxScale) },
                            { "maxSlope", Num(type.maxSlope) },
                            { "alignToSlope", type.alignToSlope },
                            { "wind", type.wind },
                            { "castShadows", type.castShadows },
                            { "collision", type.collision },
                            { "collisionRadius", Num(type.collisionRadius) },
                            { "collisionHeight", Num(type.collisionHeight) },
                            { "drawDistance", Num(type.drawDistance) }
                        };
                        if (!type.model.empty()) t["model"] = type.model;
                        if (type.impostorDistance > 0.0f) t["impostorDistance"] = Num(type.impostorDistance);
                        if (!(type.tint == Vector3(1.0f, 1.0f, 1.0f))) t["tint"] = Vec(type.tint);
                        types.push_back(t);
                    }

                    j["terrain"]["foliageTypes"] = types;
                    if (!terrain.foliage.empty()) j["terrain"]["foliage"] = terrain.EncodeFoliage();
                }

                const std::string holes = terrain.EncodeHoles();
                if (!holes.empty()) j["terrain"]["holes"] = holes;
            }

            // ---- Agua ----
            if (object.HasWater())
            {
                const Water& water = object.GetWater();
                j["water"] = {
                    { "size", Num(water.size) },
                    { "shallowColor", Vec(water.shallowColor) },
                    { "deepColor", Vec(water.deepColor) },
                    { "clarity", Num(water.clarity) },
                    { "waveHeight", Num(water.waveHeight) },
                    { "waveScale", Num(water.waveScale) },
                    { "waveSpeed", Num(water.waveSpeed) },
                    { "reflection", Num(water.reflection) },
                    { "foam", Num(water.foam) }
                };
            }

            // ---- Particulas ----
            if (object.HasParticles())
            {
                j["particles"] = SaveParticles(object.GetParticles().settings);
            }

            // ---- Animador ----
            if (object.HasAnimator())
            {
                const Animator& animator = object.GetAnimator();
                Json a;
                a["model"] = animator.GetModelPath();

                if (!animator.defaultClip.empty())
                {
                    a["clip"] = animator.defaultClip;
                }

                if (!animator.playOnStart) a["playOnStart"] = false;
                if (!animator.loop) a["loop"] = false;
                if (animator.speed != 1.0f) a["speed"] = Num(animator.speed);

                // Movimento (estados automaticos e IK).
                const LocomotionSettings& m = object.GetLocomotion();
                const LocomotionSettings defaults;

                if (m.enabled || m.lookAt || m.HasAnyClip())
                {
                    Json move;
                    move["enabled"] = m.enabled;
                    Json clips = Json::object();

                    for (int i = 0; i < static_cast<int>(MoveState::Count); ++i)
                    {
                        if (!m.clips[i].empty()) clips[MoveStateId(static_cast<MoveState>(i))] = m.clips[i];
                    }

                    if (!clips.empty()) move["clips"] = clips;
                    if (m.walkSpeed != defaults.walkSpeed) move["walkSpeed"] = Num(m.walkSpeed);
                    if (m.runSpeed != defaults.runSpeed) move["runSpeed"] = Num(m.runSpeed);
                    if (!m.matchSpeed) move["matchSpeed"] = false;
                    if (!m.feetIK) move["feetIK"] = false;
                    if (m.maxStep != defaults.maxStep) move["maxStep"] = Num(m.maxStep);
                    if (!m.alignFeet) move["alignFeet"] = false;
                    if (m.lookAt) move["lookAt"] = true;
                    if (!m.lookTarget.empty()) move["lookTarget"] = m.lookTarget;
                    if (m.lookAngle != defaults.lookAngle) move["lookAngle"] = Num(m.lookAngle);
                    a["movement"] = move;
                }

                j["animator"] = a;
            }

            // ---- Script, comportamentos e propriedades ----
            if (!object.GetScript().empty())
            {
                j["script"] = object.GetScript();
            }

            if (!object.GetBehaviors().empty())
            {
                j["behaviors"] = object.GetBehaviors();
            }

            if (!object.GetProperties().empty())
            {
                Json properties = Json::object();

                for (const auto& entry : object.GetProperties())
                {
                    const PropertyValue& value = entry.second;

                    if (const bool* flag = std::get_if<bool>(&value)) properties[entry.first] = *flag;
                    else if (const float* number = std::get_if<float>(&value)) properties[entry.first] = Num(*number);
                    else if (const std::string* text = std::get_if<std::string>(&value)) properties[entry.first] = *text;
                    else if (const Vector3* vector = std::get_if<Vector3>(&value)) properties[entry.first] = Vec(*vector);
                }

                j["properties"] = properties;
            }

            // ---- Mecanicas (Gameplay Composer) ----
            if (!object.GetMechanics().empty())
            {
                Json list = Json::array();

                for (const Mechanic& mechanic : object.GetMechanics())
                {
                    Json m;
                    m["type"] = mechanic.type;
                    m["script"] = mechanic.script;
                    if (!mechanic.enabled) m["enabled"] = false;

                    if (!mechanic.params.empty())
                    {
                        Json params = Json::object();

                        for (const auto& entry : mechanic.params)
                        {
                            const MechanicValue& value = entry.second;

                            if (const bool* flag = std::get_if<bool>(&value)) params[entry.first] = *flag;
                            else if (const float* number = std::get_if<float>(&value)) params[entry.first] = Num(*number);
                            else if (const std::string* text = std::get_if<std::string>(&value)) params[entry.first] = *text;
                            else if (const Vector3* vector = std::get_if<Vector3>(&value)) params[entry.first] = Vec(*vector);
                        }

                        m["params"] = params;
                    }

                    if (!mechanic.connections.empty())
                    {
                        Json connections = Json::array();

                        for (const MechanicConnection& c : mechanic.connections)
                        {
                            Json item;
                            item["event"] = c.event;
                            if (!c.target.empty()) item["target"] = c.target;
                            if (!c.mechanic.empty()) item["mechanic"] = c.mechanic;
                            item["action"] = c.action;
                            if (!c.argument.empty()) item["argument"] = c.argument;
                            connections.push_back(item);
                        }

                        m["connections"] = connections;
                    }

                    list.push_back(m);
                }

                j["mechanics"] = list;
            }

            return j;
        }

        // Objetos a salvar, na ordem da cena, com numeros 1, 2, 3...
        // root = nullptr: a cena toda; senao, o root e os descendentes.
        Json SaveObjects(const Scene& scene, const GameObject* root, int& customMeshes)
        {
            const auto included = [root](const GameObject& object)
            {
                if (!root)
                {
                    return true;
                }

                for (const GameObject* o = &object; o; o = o->GetParent())
                {
                    if (o == root)
                    {
                        return true;
                    }
                }

                return false;
            };

            std::vector<const GameObject*> list;

            if (root)
            {
                list.push_back(root); // o principal sempre primeiro
            }

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const GameObject* object = scene.GetGameObject(i);

                if (object && object != root && included(*object))
                {
                    list.push_back(object);
                }
            }

            std::unordered_map<const GameObject*, int> ids;

            for (size_t i = 0; i < list.size(); ++i)
            {
                ids[list[i]] = static_cast<int>(i) + 1;
            }

            Json objects = Json::array();

            for (const GameObject* object : list)
            {
                int parentId = 0;

                // O pai do prefab (fora dele) nao e salvo.
                if (object != root && object->GetParent())
                {
                    const auto it = ids.find(object->GetParent());

                    if (it != ids.end())
                    {
                        parentId = it->second;
                    }
                }

                objects.push_back(SaveObject(*object, ids[object], parentId, customMeshes));
            }

            return objects;
        }

        void WarnCustomMeshes(int count, const char* what)
        {
            if (count > 0)
            {
                std::cerr << "Aviso: " << count << " objeto(s) com malha montada no codigo (Custom); "
                          << "a malha nao vai para o " << what
                          << ". Use SetPrimitive() ou SpawnModel().\n";
            }
        }

        bool WriteFile(const std::string& path, const std::string& text)
        {
            namespace fs = std::filesystem;

            std::error_code error;

            const fs::path target(path);

            if (target.has_parent_path())
            {
                fs::create_directories(target.parent_path(), error);
            }

            // Grava num arquivo temporario e so depois troca: se o programa
            // fechar no meio, o arquivo antigo continua inteiro.
            const fs::path temporary = fs::path(path + ".tmp");

            {
                std::ofstream file(temporary, std::ios::binary);

                if (!file.is_open())
                {
                    std::cerr << "Erro: nao foi possivel gravar " << path << "\n";
                    return false;
                }

                file << text;

                if (!file.good())
                {
                    std::cerr << "Erro: falha ao gravar " << path << "\n";
                    return false;
                }
            }

            fs::rename(temporary, target, error);

            if (error)
            {
                std::cerr << "Erro: nao foi possivel substituir " << path << ": " << error.message() << "\n";
                fs::remove(temporary, error);
                return false;
            }

            return true;
        }

        // ------------------------------------------------------------
        // Leitura (tolerante: valor ausente ou de tipo errado = padrao)
        // ------------------------------------------------------------

        struct Reader
        {
            std::string label;
            int warnings = 0;

            void Warn(const std::string& message)
            {
                ++warnings;

                // Arquivo muito quebrado nao inunda o console.
                if (warnings <= 20)
                {
                    std::cerr << "Aviso (" << label << "): " << message << "\n";
                }
                else if (warnings == 21)
                {
                    std::cerr << "Aviso (" << label << "): mais avisos omitidos.\n";
                }
            }

            const Json* Find(const Json& object, const char* key)
            {
                if (!object.is_object())
                {
                    return nullptr;
                }

                const auto it = object.find(key);

                return it != object.end() ? &(*it) : nullptr;
            }

            void ReadFloat(const Json& object, const char* key, float& target)
            {
                if (const Json* value = Find(object, key))
                {
                    if (value->is_number())
                    {
                        target = value->get<float>();
                    }
                    else
                    {
                        Warn(std::string("'") + key + "' deveria ser um numero");
                    }
                }
            }

            void ReadInt(const Json& object, const char* key, int& target)
            {
                if (const Json* value = Find(object, key))
                {
                    if (value->is_number())
                    {
                        target = static_cast<int>(value->get<double>());
                    }
                    else
                    {
                        Warn(std::string("'") + key + "' deveria ser um numero");
                    }
                }
            }

            void ReadBool(const Json& object, const char* key, bool& target)
            {
                if (const Json* value = Find(object, key))
                {
                    if (value->is_boolean())
                    {
                        target = value->get<bool>();
                    }
                    else
                    {
                        Warn(std::string("'") + key + "' deveria ser true ou false");
                    }
                }
            }

            void ReadString(const Json& object, const char* key, std::string& target)
            {
                if (const Json* value = Find(object, key))
                {
                    if (value->is_string())
                    {
                        target = value->get<std::string>();
                    }
                    else
                    {
                        Warn(std::string("'") + key + "' deveria ser um texto");
                    }
                }
            }

            static bool AsVector(const Json& value, Vector3& out)
            {
                if (!value.is_array() || value.size() != 3)
                {
                    return false;
                }

                for (const Json& item : value)
                {
                    if (!item.is_number())
                    {
                        return false;
                    }
                }

                out = Vector3(value[0].get<float>(), value[1].get<float>(), value[2].get<float>());

                return true;
            }

            void ReadVector(const Json& object, const char* key, Vector3& target)
            {
                if (const Json* value = Find(object, key))
                {
                    if (!AsVector(*value, target))
                    {
                        Warn(std::string("'") + key + "' deveria ser [x, y, z]");
                    }
                }
            }
        };

        bool Parse(const std::string& text, const char* expectedFormat, Json& out, Reader& reader)
        {
            out = Json::parse(text, nullptr, false);

            if (out.is_discarded())
            {
                std::cerr << "Erro (" << reader.label << "): o arquivo nao e um JSON valido.\n";
                return false;
            }

            if (!out.is_object())
            {
                std::cerr << "Erro (" << reader.label << "): formato inesperado.\n";
                return false;
            }

            std::string format;
            reader.ReadString(out, "format", format);

            if (!format.empty() && format != expectedFormat)
            {
                std::cerr << "Erro (" << reader.label << "): e um arquivo '" << format
                          << "', esperado '" << expectedFormat << "'.\n";
                return false;
            }

            // Versao: arquivo antigo e convertido para o formato atual; de uma
            // engine mais nova abre com aviso (veja Core/FileVersion.h).
            const FileVersion::Result version = FileVersion::Upgrade(expectedFormat, out);
            const std::string note = FileVersion::Describe(expectedFormat, version, reader.label);

            if (!version.ok)
            {
                std::cerr << "Erro (" << reader.label << "): " << version.error << "\n";
                return false;
            }

            if (version.newer)
            {
                reader.Warn(note);
            }
            else if (!note.empty())
            {
                std::cout << note << "\n";
            }

            const Json* objects = reader.Find(out, "objects");

            if (objects && !objects->is_array())
            {
                std::cerr << "Erro (" << reader.label << "): 'objects' deveria ser uma lista.\n";
                return false;
            }

            return true;
        }

        void LoadMesh(GameObject& object, const Json& mesh, AssetProvider& assets, Reader& reader)
        {
            if (!mesh.is_object())
            {
                reader.Warn("'mesh' invalido no objeto '" + std::string(object.GetName()) + "'");
                return;
            }

            if (const Json* primitive = reader.Find(mesh, "primitive"))
            {
                MeshSource source;

                if (!primitive->is_string() ||
                    !MeshSource::PrimitiveFromName(primitive->get<std::string>(), source.kind))
                {
                    reader.Warn("primitiva desconhecida no objeto '" + std::string(object.GetName()) +
                                "' (use cube, plane, sphere, cylinder ou triangle)");
                    return;
                }

                reader.ReadFloat(mesh, "size", source.size);
                reader.ReadFloat(mesh, "uvRepeat", source.uvRepeat);
                reader.ReadInt(mesh, "segments", source.segments);
                reader.ReadInt(mesh, "rings", source.rings);

                // Valores absurdos digitados a mao.
                source.segments = std::clamp(source.segments, 3, 512);
                source.rings = std::clamp(source.rings, 2, 512);

                object.SetPrimitive(source);
                return;
            }

            std::string modelPath;
            reader.ReadString(mesh, "model", modelPath);

            if (modelPath.empty())
            {
                reader.Warn("'mesh' sem 'primitive' nem 'model' no objeto '" + std::string(object.GetName()) + "'");
                return;
            }

            MeshSource source = MeshSource::FromModel(modelPath, "", 0);
            reader.ReadString(mesh, "part", source.partName);
            reader.ReadInt(mesh, "partIndex", source.partIndex);

            const Model* model = assets.LoadModel(modelPath);

            if (!model || model->parts.empty())
            {
                reader.Warn("modelo nao encontrado: " + modelPath);
                object.SetMesh(Mesh(), source); // guarda a origem para nao perder ao salvar
                return;
            }

            // Escolhe a parte: indice + nome batendo; senao pelo nome; senao pelo indice.
            const ModelPart* part = nullptr;
            const int count = static_cast<int>(model->parts.size());
            const bool validIndex = source.partIndex >= 0 && source.partIndex < count;

            if (validIndex && model->parts[static_cast<size_t>(source.partIndex)].name == source.partName)
            {
                part = &model->parts[static_cast<size_t>(source.partIndex)];
            }

            for (int i = 0; !part && i < count; ++i)
            {
                if (model->parts[static_cast<size_t>(i)].name == source.partName)
                {
                    part = &model->parts[static_cast<size_t>(i)];
                    source.partIndex = i;
                }
            }

            // Cena antiga: a peca juntada por material (antes de separar as rodas etc.).
            for (const ModelPart& merged : model->mergedParts)
            {
                if (!part && merged.name == source.partName)
                {
                    part = &merged;
                }
            }

            if (!part && validIndex)
            {
                part = &model->parts[static_cast<size_t>(source.partIndex)];
            }

            if (!part)
            {
                reader.Warn("parte '" + source.partName + "' nao existe em " + modelPath);
                object.SetMesh(Mesh(), source);
                return;
            }

            object.SetMesh(part->mesh, source);
        }

        void LoadMaterial(Material& material, const std::string& owner, const Json& json, AssetProvider& assets, Reader& reader)
        {
            if (!json.is_object())
            {
                reader.Warn("'material' invalido em '" + owner + "'");
                return;
            }

            std::string assetPath;
            reader.ReadString(json, "asset", assetPath);
            material.SetAssetSource(assetPath);

            Vector3 color = material.GetBaseColor();
            float metallic = material.GetMetallic();
            float roughness = material.GetRoughness();
            std::string texturePath;

            reader.ReadVector(json, "color", color);
            reader.ReadFloat(json, "metallic", metallic);
            reader.ReadFloat(json, "roughness", roughness);
            reader.ReadString(json, "texture", texturePath);

            material.SetBaseColor(color);
            material.SetMetallic(std::clamp(metallic, 0.0f, 1.0f));
            material.SetRoughness(std::clamp(roughness, 0.0f, 1.0f));

            if (!texturePath.empty())
            {
                Texture* texture = assets.LoadTexture(texturePath);

                material.SetTexture(texture);

                if (!texture)
                {
                    reader.Warn("textura nao encontrada: " + texturePath);
                    material.SetTextureSource(texturePath); // guardada para o proximo save
                }
            }

            MaterialSurface& surface = material.GetSurface();

            auto map = [&](const char* key, MaterialMap& target, bool srgb)
            {
                std::string path;
                reader.ReadString(json, key, path);

                if (path.empty())
                {
                    return;
                }

                target.source = path; // guardado mesmo se o arquivo sumiu
                target.texture = assets.LoadTexture(path, srgb);

                if (!target.texture)
                {
                    reader.Warn("textura nao encontrada: " + path);
                }
            };

            map("normalMap", surface.normalMap, false);
            map("metalRoughMap", surface.metalRoughMap, false);
            map("emissionMap", surface.emissionMap, true);

            reader.ReadFloat(json, "normalStrength", surface.normalStrength);
            reader.ReadVector(json, "emission", surface.emissionColor);
            reader.ReadFloat(json, "emissionStrength", surface.emissionStrength);
            reader.ReadFloat(json, "opacity", surface.opacity);
            reader.ReadFloat(json, "alphaCutoff", surface.alphaCutoff);
            reader.ReadBool(json, "doubleSided", surface.doubleSided);
            surface.opacity = std::clamp(surface.opacity, 0.0f, 1.0f);

            if (const Json* tiling = reader.Find(json, "tiling"))
            {
                if (tiling->is_array() && tiling->size() == 2 && (*tiling)[0].is_number() && (*tiling)[1].is_number())
                {
                    surface.tilingU = (*tiling)[0].get<float>();
                    surface.tilingV = (*tiling)[1].get<float>();
                }
                else
                {
                    reader.Warn("'tiling' deveria ser [u, v]");
                }
            }

            std::string alphaMode;
            reader.ReadString(json, "alphaMode", alphaMode);

            if (alphaMode == "cutout") surface.alphaMode = AlphaMode::Cutout;
            else if (alphaMode == "blend") surface.alphaMode = AlphaMode::Blend;
            else if (!alphaMode.empty() && alphaMode != "opaque")
                reader.Warn("alphaMode '" + alphaMode + "' desconhecido (use opaque, cutout ou blend)");
        }

        void LoadMaterial(GameObject& object, const Json& json, AssetProvider& assets, Reader& reader)
        {
            LoadMaterial(object.GetMaterial(), "objeto '" + std::string(object.GetName()) + "'", json, assets, reader);
        }

        void LoadParticles(GameObject& object, const Json& json, AssetProvider& assets, Reader& reader)
        {
            if (!json.is_object())
            {
                reader.Warn("'particles' invalido no objeto '" + std::string(object.GetName()) + "'");
                return;
            }

            ParticleSettings p;

            auto pair = [&](const char* key, float& a, float& b)
            {
                const Json* value = reader.Find(json, key);

                if (value && value->is_array() && value->size() == 2 && (*value)[0].is_number() && (*value)[1].is_number())
                {
                    a = (*value)[0].get<float>();
                    b = (*value)[1].get<float>();
                }
                else if (value)
                {
                    reader.Warn(std::string("'") + key + "' deveria ser [inicio, fim]");
                }
            };

            reader.ReadBool(json, "playOnStart", p.playOnStart);
            reader.ReadBool(json, "loop", p.loop);
            reader.ReadFloat(json, "duration", p.duration);
            reader.ReadFloat(json, "rate", p.rate);
            reader.ReadInt(json, "burst", p.burst);
            reader.ReadInt(json, "maxParticles", p.maxParticles);
            pair("lifetime", p.lifetimeMin, p.lifetimeMax);
            pair("speed", p.speedMin, p.speedMax);
            reader.ReadVector(json, "direction", p.direction);
            reader.ReadFloat(json, "spread", p.spread);
            reader.ReadFloat(json, "emitRadius", p.emitRadius);
            reader.ReadVector(json, "gravity", p.gravity);
            reader.ReadFloat(json, "drag", p.drag);
            pair("size", p.startSize, p.endSize);
            reader.ReadVector(json, "startColor", p.startColor);
            reader.ReadVector(json, "endColor", p.endColor);
            pair("alpha", p.startAlpha, p.endAlpha);
            reader.ReadFloat(json, "brightness", p.brightness);
            reader.ReadFloat(json, "spin", p.spin);
            reader.ReadFloat(json, "stretch", p.stretch);
            reader.ReadBool(json, "worldSpace", p.worldSpace);
            reader.ReadString(json, "texture", p.texturePath);

            std::string blend = "additive";
            reader.ReadString(json, "blend", blend);
            p.blend = blend == "alpha" ? ParticleBlend::Alpha : ParticleBlend::Additive;

            if (!p.texturePath.empty())
            {
                p.texture = assets.LoadTexture(p.texturePath);

                if (!p.texture)
                {
                    reader.Warn("textura das particulas nao encontrada: " + p.texturePath);
                }
            }

            object.AddParticles(p);
        }

        void LoadPhysics(GameObject& object, const Json& entry, Reader& reader)
        {
            if (const Json* c = reader.Find(entry, "collider"))
            {
                std::string shape;
                reader.ReadString(*c, "shape", shape);

                Vector3 offset(0.0f, 0.0f, 0.0f);
                reader.ReadVector(*c, "offset", offset);

                if (shape == "sphere")
                {
                    float radius = 0.5f;
                    reader.ReadFloat(*c, "radius", radius);
                    object.SetSphereCollider(radius, offset);
                }
                else if (shape == "box")
                {
                    Vector3 halfExtents(0.5f, 0.5f, 0.5f);
                    reader.ReadVector(*c, "halfExtents", halfExtents);
                    object.SetBoxCollider(halfExtents, offset);
                }
                else if (shape == "capsule" || shape == "cylinder")
                {
                    float radius = 0.5f;
                    float halfHeight = 0.5f;
                    reader.ReadFloat(*c, "radius", radius);
                    reader.ReadFloat(*c, "halfHeight", halfHeight);

                    if (shape == "capsule") object.SetCapsuleCollider(radius, halfHeight, offset);
                    else object.SetCylinderCollider(radius, halfHeight, offset);
                }
                else if (shape == "mesh")
                {
                    // Guarda mesmo sem malha ainda: ela pode chegar depois.
                    object.GetCollider().shape = ColliderShape::Mesh;
                    object.GetCollider().offset = Vector3(0.0f, 0.0f, 0.0f);
                }
                else
                {
                    reader.Warn("colisor '" + shape + "' desconhecido no objeto '" +
                                std::string(object.GetName()) + "' (use box, sphere, capsule, cylinder ou mesh)");
                }

                bool trigger = false;
                reader.ReadBool(*c, "trigger", trigger);
                object.SetTrigger(trigger);
            }

            if (const Json* b = reader.Find(entry, "body"))
            {
                std::string type = "static";
                reader.ReadString(*b, "type", type);

                if (type == "dynamic") object.SetBodyType(BodyType::Dynamic);
                else if (type == "kinematic") object.SetBodyType(BodyType::Kinematic);
                else if (type == "character") object.SetBodyType(BodyType::Character);
                else if (type == "static") object.SetBodyType(BodyType::Static);
                else reader.Warn("corpo '" + type + "' desconhecido (use static, dynamic, kinematic ou character)");

                RigidBody& body = object.GetBody();

                reader.ReadFloat(*b, "mass", body.mass);
                reader.ReadFloat(*b, "restitution", body.restitution);
                reader.ReadFloat(*b, "friction", body.friction);
                reader.ReadFloat(*b, "gravityScale", body.gravityScale);
                reader.ReadFloat(*b, "linearDamping", body.linearDamping);
                reader.ReadBool(*b, "freezeRotation", body.freezeRotation);
                reader.ReadFloat(*b, "stepHeight", body.stepHeight);
                reader.ReadFloat(*b, "maxSlope", body.maxSlope);
                reader.ReadVector(*b, "velocity", body.velocity);
                reader.ReadVector(*b, "angularVelocity", body.angularVelocity);

                body.mass = std::max(body.mass, 0.001f);
            }
        }

        void LoadProperties(GameObject& object, const Json& json, Reader& reader)
        {
            if (!json.is_object())
            {
                reader.Warn("'properties' deveria ser um objeto { \"nome\": valor }");
                return;
            }

            for (auto it = json.begin(); it != json.end(); ++it)
            {
                const Json& value = it.value();
                Vector3 vector;

                if (value.is_boolean()) object.SetProperty(it.key(), value.get<bool>());
                else if (value.is_number()) object.SetProperty(it.key(), value.get<float>());
                else if (value.is_string()) object.SetProperty(it.key(), value.get<std::string>());
                else if (Reader::AsVector(value, vector)) object.SetProperty(it.key(), vector);
                else reader.Warn("propriedade '" + it.key() + "' com tipo nao suportado");
            }
        }

        void LoadMechanics(GameObject& object, const Json& json, Reader& reader)
        {
            if (!json.is_array())
            {
                reader.Warn("'mechanics' deveria ser uma lista");
                return;
            }

            for (const Json& entry : json)
            {
                if (!entry.is_object())
                {
                    continue;
                }

                Mechanic mechanic;
                reader.ReadString(entry, "type", mechanic.type);
                reader.ReadString(entry, "script", mechanic.script);
                reader.ReadBool(entry, "enabled", mechanic.enabled);

                if (mechanic.type.empty() || mechanic.script.empty())
                {
                    reader.Warn("mecanica sem 'type' ou 'script' em '" + std::string(object.GetName()) + "'; ignorada");
                    continue;
                }

                if (const Json* params = reader.Find(entry, "params"))
                {
                    if (params->is_object())
                    {
                        for (auto it = params->begin(); it != params->end(); ++it)
                        {
                            const Json& value = it.value();
                            Vector3 vector;

                            if (value.is_boolean()) mechanic.params[it.key()] = value.get<bool>();
                            else if (value.is_number()) mechanic.params[it.key()] = value.get<float>();
                            else if (value.is_string()) mechanic.params[it.key()] = value.get<std::string>();
                            else if (Reader::AsVector(value, vector)) mechanic.params[it.key()] = vector;
                            else reader.Warn("parametro '" + it.key() + "' da mecanica '" + mechanic.type + "' com tipo nao suportado");
                        }
                    }
                    else
                    {
                        reader.Warn("'params' da mecanica '" + mechanic.type + "' deveria ser um objeto");
                    }
                }

                if (const Json* connections = reader.Find(entry, "connections"))
                {
                    if (connections->is_array())
                    {
                        for (const Json& c : *connections)
                        {
                            if (!c.is_object()) continue;
                            MechanicConnection connection;
                            reader.ReadString(c, "event", connection.event);
                            reader.ReadString(c, "target", connection.target);
                            reader.ReadString(c, "mechanic", connection.mechanic);
                            reader.ReadString(c, "action", connection.action);
                            reader.ReadString(c, "argument", connection.argument);

                            if (!connection.event.empty() && !connection.action.empty())
                            {
                                mechanic.connections.push_back(connection);
                            }
                        }
                    }
                    else
                    {
                        reader.Warn("'connections' da mecanica '" + mechanic.type + "' deveria ser uma lista");
                    }
                }

                object.GetMechanics().push_back(std::move(mechanic));
            }
        }

        // Cria os objetos da lista. Devolve o primeiro objeto sem pai
        // (o principal de um prefab), ou nullptr se a lista estiver vazia.
        GameObject* CreateObjects(Scene& scene, const Json& objects, AssetProvider& assets, Reader& reader)
        {
            struct Pending
            {
                GameObject* object;
                const Json* entry;
            };

            std::vector<Pending> created;
            std::unordered_map<int, GameObject*> byId;

            for (const Json& entry : objects)
            {
                if (!entry.is_object())
                {
                    reader.Warn("item da lista 'objects' ignorado (nao e um objeto)");
                    continue;
                }

                std::string name = "GameObject";
                reader.ReadString(entry, "name", name);

                GameObject& object = scene.CreateGameObject(name.c_str());

                int id = 0;
                reader.ReadInt(entry, "id", id);

                if (id != 0)
                {
                    if (!byId.emplace(id, &object).second)
                    {
                        reader.Warn("id " + std::to_string(id) + " repetido (objeto '" + name + "')");
                    }
                }

                bool active = true;
                reader.ReadBool(entry, "active", active);
                object.SetActive(active);

                bool locked = false;
                reader.ReadBool(entry, "locked", locked);
                object.SetLocked(locked);

                std::string uiScreen;
                reader.ReadString(entry, "uiScreen", uiScreen);
                object.SetUIScreen(uiScreen);

                std::string prefab;
                reader.ReadString(entry, "prefab", prefab);
                object.SetPrefabSource(prefab);

                int prefabNode = 0;
                reader.ReadInt(entry, "prefabNode", prefabNode);
                object.SetPrefabNode(static_cast<unsigned int>(std::max(prefabNode, 0)));

                if (const Json* overrides = reader.Find(entry, "overrides"); overrides && overrides->is_array())
                {
                    std::vector<std::string> list;
                    for (const Json& item : *overrides) if (item.is_string()) list.push_back(item.get<std::string>());
                    object.SetPrefabOverrides(std::move(list));
                }

                if (const Json* t = reader.Find(entry, "transform"))
                {
                    Transform& transform = object.GetTransform();
                    Vector3 rotationDegrees = ToDegrees(transform.rotation);

                    reader.ReadVector(*t, "position", transform.position);
                    reader.ReadVector(*t, "rotation", rotationDegrees);
                    reader.ReadVector(*t, "scale", transform.scale);

                    transform.rotation = ToRadians(rotationDegrees);
                }

                if (const Json* mesh = reader.Find(entry, "mesh"))
                {
                    LoadMesh(object, *mesh, assets, reader);
                }

                if (const Json* material = reader.Find(entry, "material"))
                {
                    LoadMaterial(object, *material, assets, reader);
                }

                bool castShadows = true;
                reader.ReadBool(entry, "castShadows", castShadows);
                object.SetCastShadows(castShadows);

                Vector3 speedDegrees(0.0f, 0.0f, 0.0f);
                reader.ReadVector(entry, "rotationSpeed", speedDegrees);
                object.SetRotationSpeed(ToRadians(speedDegrees));

                LoadPhysics(object, entry, reader);

                if (const Json* properties = reader.Find(entry, "properties"))
                {
                    LoadProperties(object, *properties, reader);
                }

                if (const Json* mechanics = reader.Find(entry, "mechanics"))
                {
                    LoadMechanics(object, *mechanics, reader);
                }

                created.push_back({ &object, &entry });
            }

            // Pais depois de todos existirem (o pai pode vir depois do filho).
            for (const Pending& item : created)
            {
                int parentId = 0;
                reader.ReadInt(*item.entry, "parent", parentId);

                if (parentId == 0)
                {
                    continue;
                }

                const auto it = byId.find(parentId);

                if (it == byId.end())
                {
                    reader.Warn("objeto '" + std::string(item.object->GetName()) + "': pai " +
                                std::to_string(parentId) + " nao existe; ficou sem pai");
                    continue;
                }

                item.object->SetParent(it->second);

                if (item.object->GetParent() != it->second)
                {
                    reader.Warn("objeto '" + std::string(item.object->GetName()) +
                                "': hierarquia em ciclo; ficou sem pai");
                }
            }

            // Luzes.
            for (const Pending& item : created)
            {
                const Json* json = reader.Find(*item.entry, "light");

                if (!json || !json->is_object())
                {
                    continue;
                }

                Light light;
                std::string type = "point";
                reader.ReadString(*json, "type", type);
                light.type = type == "spot" ? LightType::Spot : LightType::Point;

                if (type != "spot" && type != "point")
                {
                    reader.Warn("luz '" + type + "' desconhecida (use \"point\" ou \"spot\")");
                }

                reader.ReadVector(*json, "color", light.color);
                reader.ReadFloat(*json, "intensity", light.intensity);
                reader.ReadFloat(*json, "range", light.range);
                reader.ReadFloat(*json, "innerAngle", light.innerAngle);
                reader.ReadFloat(*json, "outerAngle", light.outerAngle);
                reader.ReadBool(*json, "enabled", light.enabled);
                reader.ReadBool(*json, "castShadows", light.castShadows);
                item.object->SetLight(light);
            }

            // Sondas de luz e LOD.
            for (const Pending& item : created)
            {
                if (const Json* json = reader.Find(*item.entry, "lightProbe"); json && json->is_object())
                {
                    LightProbe probe;
                    reader.ReadFloat(*json, "radius", probe.radius);
                    reader.ReadFloat(*json, "intensity", probe.intensity);
                    reader.ReadBool(*json, "reflections", probe.reflections);
                    const auto sh = json->find("sh");
                    if (sh != json->end() && sh->is_array() && sh->size() == 9u)
                    {
                        probe.baked = true;
                        for (size_t k = 0; k < 9; ++k)
                        {
                            const Json& c = (*sh)[k];
                            if (c.is_array() && c.size() == 3u && c[0].is_number() && c[1].is_number() && c[2].is_number())
                                probe.sh[k] = Vector3(c[0].get<float>(), c[1].get<float>(), c[2].get<float>());
                            else
                                probe.baked = false;
                        }
                    }
                    item.object->SetLightProbe(probe);
                }

                if (const Json* json = reader.Find(*item.entry, "reactions"); json && json->is_array())
                {
                    auto readValues = [](const Json& owner, std::map<std::string, std::string>& out)
                    {
                        const auto values = owner.find("values");
                        if (values == owner.end() || !values->is_object()) return;
                        for (auto it = values->begin(); it != values->end(); ++it)
                        {
                            if (it.value().is_string()) out[it.key()] = it.value().get<std::string>();
                            else if (it.value().is_number() || it.value().is_boolean()) out[it.key()] = it.value().dump();
                        }
                    };

                    for (const Json& entry : *json)
                    {
                        if (!entry.is_object()) continue;
                        Reaction reaction;
                        reader.ReadString(entry, "when", reaction.when);
                        reader.ReadBool(entry, "once", reaction.once);
                        reader.ReadBool(entry, "enabled", reaction.enabled);
                        readValues(entry, reaction.values);
                        const auto steps = entry.find("do");
                        if (steps != entry.end() && steps->is_array())
                        {
                            for (const Json& st : *steps)
                            {
                                if (!st.is_object()) continue;
                                ReactionStep step;
                                reader.ReadString(st, "type", step.type);
                                readValues(st, step.values);
                                if (!step.type.empty()) reaction.steps.push_back(step);
                            }
                        }
                        item.object->GetReactions().push_back(reaction);
                    }
                }

                if (const Json* json = reader.Find(*item.entry, "timelines"); json && json->is_array())
                {
                    for (const Json& entry : *json)
                    {
                        if (!entry.is_object()) continue;
                        Timeline timeline;
                        reader.ReadString(entry, "name", timeline.name);
                        reader.ReadFloat(entry, "length", timeline.length);
                        reader.ReadBool(entry, "loop", timeline.loop);
                        reader.ReadBool(entry, "playOnStart", timeline.playOnStart);
                        reader.ReadFloat(entry, "speed", timeline.speed);
                        timeline.length = std::max(timeline.length, 0.05f);
                        const auto tracks = entry.find("tracks");

                        if (tracks != entry.end() && tracks->is_array())
                        {
                            for (const Json& tr : *tracks)
                            {
                                if (!tr.is_object()) continue;
                                TimelineTrack track;
                                reader.ReadString(tr, "target", track.target);
                                reader.ReadBool(tr, "enabled", track.enabled);
                                std::string property;
                                reader.ReadString(tr, "property", property);
                                if (!TimelineEval::PropertyFromId(property, track.property))
                                {
                                    reader.Warn("trilha da linha do tempo com propriedade desconhecida \"" + property + "\" (ignorada)");
                                    continue;
                                }
                                const auto keys = tr.find("keys");
                                if (keys != tr.end() && keys->is_array())
                                {
                                    for (const Json& k : *keys)
                                    {
                                        if (!k.is_object()) continue;
                                        TimelineKey key;
                                        reader.ReadFloat(k, "t", key.time);
                                        reader.ReadVector(k, "v", key.value);
                                        reader.ReadString(k, "text", key.text);
                                        std::string ease;
                                        reader.ReadString(k, "ease", ease);
                                        key.ease = ease.empty() ? Ease::Smooth : Easing::FromId(ease.c_str());
                                        track.keys.push_back(key);
                                    }
                                }
                                track.Sort();
                                timeline.tracks.push_back(track);
                            }
                        }

                        item.object->GetTimelines().push_back(timeline);
                    }
                }

                if (const Json* json = reader.Find(*item.entry, "lod"); json && json->is_object())
                {
                    LodSettings& lod = item.object->GetLod();
                    lod.enabled = true;
                    reader.ReadFloat(*json, "distance1", lod.distance1);
                    reader.ReadFloat(*json, "distance2", lod.distance2);
                    reader.ReadFloat(*json, "quality1", lod.quality1);
                    reader.ReadFloat(*json, "quality2", lod.quality2);
                    reader.ReadFloat(*json, "cullDistance", lod.cullDistance);
                }
            }

            // Juntas e veiculos.
            for (const Pending& item : created)
            {
                if (const Json* json = reader.Find(*item.entry, "joint"))
                {
                    JointSettings joint;
                    std::string type = "hinge";
                    reader.ReadString(*json, "type", type);

                    if (type == "fixed") joint.type = JointType::Fixed;
                    else if (type == "point") joint.type = JointType::Point;
                    else if (type == "distance") joint.type = JointType::Distance;
                    else if (type == "spring") joint.type = JointType::Spring;
                    else if (type == "slider") joint.type = JointType::Slider;
                    else if (type != "hinge") reader.Warn("junta '" + type + "' desconhecida (use fixed, hinge, point, distance, spring ou slider)");

                    reader.ReadString(*json, "target", joint.target);
                    reader.ReadVector(*json, "anchor", joint.anchor);
                    reader.ReadVector(*json, "targetAnchor", joint.targetAnchor);
                    reader.ReadVector(*json, "axis", joint.axis);
                    reader.ReadFloat(*json, "minDistance", joint.minDistance);
                    reader.ReadFloat(*json, "maxDistance", joint.maxDistance);
                    reader.ReadFloat(*json, "springFrequency", joint.springFrequency);
                    reader.ReadFloat(*json, "springDamping", joint.springDamping);

                    if (const Json* limits = reader.Find(*json, "limits"))
                    {
                        if (limits->is_array() && limits->size() == 2 && (*limits)[0].is_number() && (*limits)[1].is_number())
                        {
                            joint.limits = true;
                            joint.minLimit = (*limits)[0].get<float>();
                            joint.maxLimit = (*limits)[1].get<float>();
                        }
                    }

                    if (const Json* motor = reader.Find(*json, "motor"))
                    {
                        joint.motor = true;
                        reader.ReadFloat(*motor, "speed", joint.motorSpeed);
                        reader.ReadFloat(*motor, "force", joint.motorForce);
                    }

                    item.object->SetJoint(joint);
                }

                if (const Json* json = reader.Find(*item.entry, "health"))
                {
                    HealthSettings h;
                    reader.ReadFloat(*json, "max", h.maxHealth);
                    reader.ReadFloat(*json, "invulnerable", h.invulnerableTime);
                    reader.ReadFloat(*json, "regeneration", h.regeneration);
                    reader.ReadInt(*json, "team", h.team);
                    reader.ReadBool(*json, "destroyOnDeath", h.destroyOnDeath);
                    reader.ReadFloat(*json, "destroyDelay", h.destroyDelay);
                    h.maxHealth = std::max(0.01f, h.maxHealth);
                    item.object->AddHealth(h);
                }

                if (const Json* json = reader.Find(*item.entry, "navAgent"))
                {
                    NavAgentSettings a;
                    reader.ReadFloat(*json, "speed", a.speed);
                    reader.ReadFloat(*json, "turnSpeed", a.turnSpeed);
                    reader.ReadFloat(*json, "stoppingDistance", a.stoppingDistance);
                    reader.ReadBool(*json, "rotate", a.rotate);
                    item.object->AddNavAgent(a);
                }

                if (const Json* json = reader.Find(*item.entry, "vehicle"))
                {
                    VehicleSettings v;
                    reader.ReadFloat(*json, "wheelRadius", v.wheelRadius);
                    reader.ReadFloat(*json, "wheelWidth", v.wheelWidth);
                    reader.ReadFloat(*json, "suspensionLength", v.suspensionLength);
                    reader.ReadFloat(*json, "suspensionFrequency", v.suspensionFrequency);
                    reader.ReadFloat(*json, "suspensionDamping", v.suspensionDamping);
                    reader.ReadFloat(*json, "engineTorque", v.engineTorque);
                    reader.ReadFloat(*json, "maxRpm", v.maxRpm);
                    reader.ReadFloat(*json, "maxSteerAngle", v.maxSteerAngle);
                    reader.ReadFloat(*json, "brakeTorque", v.brakeTorque);
                    reader.ReadBool(*json, "fourWheelDrive", v.fourWheelDrive);

                    if (const Json* positions = reader.Find(*json, "wheelPositions"))
                    {
                        if (positions->is_array())
                        {
                            for (const Json& p : *positions)
                            {
                                if (p.is_array() && p.size() == 3) v.wheelPositions.emplace_back(p[0].get<float>(), p[1].get<float>(), p[2].get<float>());
                            }
                        }
                    }

                    if (const Json* names = reader.Find(*json, "wheelObjects"))
                    {
                        if (names->is_array())
                        {
                            for (const Json& n : *names) v.wheelObjects.push_back(n.is_string() ? n.get<std::string>() : std::string());
                        }
                    }

                    item.object->SetVehicle(v);
                }
            }

            // Agua (a malha e refeita pelo componente; o material ja veio do arquivo).
            for (const Pending& item : created)
            {
                const Json* json = reader.Find(*item.entry, "water");

                if (!json || !json->is_object())
                {
                    continue;
                }

                Water water;
                reader.ReadFloat(*json, "size", water.size);
                reader.ReadVector(*json, "shallowColor", water.shallowColor);
                reader.ReadVector(*json, "deepColor", water.deepColor);
                reader.ReadFloat(*json, "clarity", water.clarity);
                reader.ReadFloat(*json, "waveHeight", water.waveHeight);
                reader.ReadFloat(*json, "waveScale", water.waveScale);
                reader.ReadFloat(*json, "waveSpeed", water.waveSpeed);
                reader.ReadFloat(*json, "reflection", water.reflection);
                reader.ReadFloat(*json, "foam", water.foam);
                water.size = std::clamp(water.size, 1.0f, 4000.0f);
                water.clarity = std::max(water.clarity, 0.05f);
                water.waveScale = std::max(water.waveScale, 0.1f);
                item.object->SetWater(water);
            }

            // Terrenos (a malha e refeita a partir das alturas).
            for (const Pending& item : created)
            {
                const Json* json = reader.Find(*item.entry, "terrain");

                if (!json || !json->is_object())
                {
                    continue;
                }

                int resolution = 129;
                float size = 64.0f;
                float maxHeight = 8.0f;
                std::string heights;
                reader.ReadInt(*json, "resolution", resolution);
                reader.ReadFloat(*json, "size", size);
                reader.ReadFloat(*json, "maxHeight", maxHeight);
                reader.ReadString(*json, "heights", heights);

                const Collider collider = item.object->GetCollider();
                Terrain& terrain = item.object->AddTerrain(std::clamp(resolution, 2, 1025), size, maxHeight);

                if (!heights.empty() && !terrain.DecodeHeights(heights))
                {
                    reader.Warn("terreno do objeto '" + std::string(item.object->GetName()) + "': alturas invalidas (ficou plano)");
                }

                // Camadas pintadas.
                if (const Json* layers = reader.Find(*json, "layers"); layers && layers->is_array())
                {
                    for (const Json& entry : *layers)
                    {
                        if (!entry.is_object() || static_cast<int>(terrain.layers.size()) >= Terrain::MaxLayers) continue;

                        Terrain::Layer layer;
                        reader.ReadString(entry, "texture", layer.texture);
                        reader.ReadFloat(entry, "tiling", layer.tiling);
                        reader.ReadVector(entry, "tint", layer.tint);
                        reader.ReadString(entry, "normal", layer.normalMap);
                        reader.ReadFloat(entry, "normalStrength", layer.normalStrength);
                        layer.tiling = std::max(layer.tiling, 0.1f);

                        if (!layer.normalMap.empty())
                        {
                            layer.normalRef = assets.LoadTexture(layer.normalMap, false);
                            if (!layer.normalRef) reader.Warn("terreno: normal map da camada nao encontrado: " + layer.normalMap);
                        }

                        if (!layer.texture.empty())
                        {
                            layer.textureRef = assets.LoadTexture(layer.texture, true);

                            if (!layer.textureRef)
                            {
                                reader.Warn("terreno: textura da camada nao encontrada: " + layer.texture);
                            }
                        }

                        terrain.layers.push_back(layer);
                    }

                    std::string splat;
                    reader.ReadString(*json, "splat", splat);

                    if (!terrain.layers.empty() && (splat.empty() || !terrain.DecodeSplat(splat)))
                    {
                        if (!splat.empty()) reader.Warn("terreno: pintura invalida (ficou so a primeira camada)");
                        terrain.splat.clear();
                        terrain.EnsureSplat();
                    }
                }

                reader.ReadFloat(*json, "heightBlend", terrain.heightBlend);
                terrain.heightBlend = std::clamp(terrain.heightBlend, 0.0f, 1.0f);
                reader.ReadBool(*json, "antiTiling", terrain.antiTiling);

                if (const Json* types = reader.Find(*json, "foliageTypes"); types && types->is_array())
                {
                    for (const Json& entry : *types)
                    {
                        if (!entry.is_object() || terrain.foliageTypes.size() >= 32) continue;

                        Terrain::FoliageType type;
                        int shape = 0;
                        reader.ReadInt(entry, "shape", shape);
                        type.shape = static_cast<Terrain::FoliageShape>(std::clamp(shape, 0, static_cast<int>(Terrain::FoliageShape::Model)));
                        reader.ReadString(entry, "name", type.name);
                        reader.ReadString(entry, "model", type.model);
                        reader.ReadFloat(entry, "density", type.density);
                        reader.ReadFloat(entry, "minScale", type.minScale);
                        reader.ReadFloat(entry, "maxScale", type.maxScale);
                        reader.ReadFloat(entry, "maxSlope", type.maxSlope);
                        reader.ReadBool(entry, "alignToSlope", type.alignToSlope);
                        reader.ReadBool(entry, "wind", type.wind);
                        reader.ReadBool(entry, "castShadows", type.castShadows);
                        reader.ReadBool(entry, "collision", type.collision);
                        reader.ReadFloat(entry, "collisionRadius", type.collisionRadius);
                        reader.ReadFloat(entry, "collisionHeight", type.collisionHeight);
                        reader.ReadFloat(entry, "drawDistance", type.drawDistance);
                        type.impostorDistance = 0.0f;
                        reader.ReadFloat(entry, "impostorDistance", type.impostorDistance);
                        reader.ReadVector(entry, "tint", type.tint);
                        type.density = std::clamp(type.density, 0.0005f, 50.0f);
                        type.maxScale = std::max(type.maxScale, type.minScale);

                        if (type.shape == Terrain::FoliageShape::Model && !type.model.empty())
                        {
                            type.modelRef = assets.LoadModel(type.model);

                            if (!type.modelRef)
                            {
                                reader.Warn("folhagem: modelo nao encontrado: " + type.model);
                            }
                            else
                            {
                                for (const ModelPart& part : type.modelRef->parts)
                                {
                                    type.partTextures.push_back(part.texturePath.empty() ? nullptr : assets.LoadTexture(part.texturePath, true));
                                }
                            }
                        }

                        terrain.foliageTypes.push_back(type);
                    }

                    std::string foliage;
                    reader.ReadString(*json, "foliage", foliage);

                    if (!foliage.empty() && !terrain.DecodeFoliage(foliage))
                    {
                        reader.Warn("terreno: folhagem invalida (ignorada)");
                    }
                }

                std::string holes;
                reader.ReadString(*json, "holes", holes);

                if (!holes.empty() && !terrain.DecodeHoles(holes))
                {
                    reader.Warn("terreno: buracos invalidos (ignorados)");
                }

                item.object->RebuildTerrainMesh();

                // Mantem o colisor que estava no arquivo (ou nenhum).
                if (collider.shape == ColliderShape::None) item.object->RemoveCollider();
                else item.object->GetCollider() = collider;
            }

            // Particulas.
            for (const Pending& item : created)
            {
                if (const Json* json = reader.Find(*item.entry, "particles"))
                {
                    LoadParticles(*item.object, *json, assets, reader);
                }
            }

            // Animadores (o esqueleto vem do modelo).
            for (const Pending& item : created)
            {
                const Json* json = reader.Find(*item.entry, "animator");

                if (!json || !json->is_object())
                {
                    continue;
                }

                std::string modelPath;
                reader.ReadString(*json, "model", modelPath);

                const Model* model = modelPath.empty() ? nullptr : assets.LoadModel(modelPath);

                if (!model || !model->animation)
                {
                    reader.Warn("animador do objeto '" + std::string(item.object->GetName()) +
                                "': o modelo '" + modelPath + "' nao tem esqueleto");
                    continue;
                }

                Animator& animator = item.object->GetAnimator();
                reader.ReadString(*json, "clip", animator.defaultClip);
                reader.ReadBool(*json, "playOnStart", animator.playOnStart);
                reader.ReadBool(*json, "loop", animator.loop);
                reader.ReadFloat(*json, "speed", animator.speed);
                item.object->SetAnimator(model->animation, modelPath);

                if (const Json* move = reader.Find(*json, "movement"); move && move->is_object())
                {
                    LocomotionSettings& m = item.object->GetLocomotion();
                    reader.ReadBool(*move, "enabled", m.enabled);

                    if (const Json* clips = reader.Find(*move, "clips"); clips && clips->is_object())
                    {
                        for (int i = 0; i < static_cast<int>(MoveState::Count); ++i)
                        {
                            reader.ReadString(*clips, MoveStateId(static_cast<MoveState>(i)), m.clips[i]);
                        }
                    }

                    reader.ReadFloat(*move, "walkSpeed", m.walkSpeed);
                    reader.ReadFloat(*move, "runSpeed", m.runSpeed);
                    reader.ReadBool(*move, "matchSpeed", m.matchSpeed);
                    reader.ReadBool(*move, "feetIK", m.feetIK);
                    reader.ReadFloat(*move, "maxStep", m.maxStep);
                    reader.ReadBool(*move, "alignFeet", m.alignFeet);
                    reader.ReadBool(*move, "lookAt", m.lookAt);
                    reader.ReadString(*move, "lookTarget", m.lookTarget);
                    reader.ReadFloat(*move, "lookAngle", m.lookAngle);
                    m.walkSpeed = std::clamp(m.walkSpeed, 0.05f, 50.0f);
                    m.runSpeed = std::clamp(m.runSpeed, 0.1f, 80.0f);
                    m.maxStep = std::clamp(m.maxStep, 0.0f, 5.0f);
                    m.lookAngle = std::clamp(m.lookAngle, 5.0f, 170.0f);
                }
            }

            // Script Lua (so o caminho; quem roda e o ScriptSystem).
            for (const Pending& item : created)
            {
                const Json* script = reader.Find(*item.entry, "script");

                if (script && script->is_string())
                {
                    item.object->SetScript(script->get<std::string>());
                }
                else if (script)
                {
                    reader.Warn("'script' deveria ser o caminho de um arquivo .lua");
                }
            }

            // Comportamentos por ultimo: ja encontram propriedades, pais e filhos.
            std::unordered_set<std::string> unknown;

            for (const Pending& item : created)
            {
                const Json* list = reader.Find(*item.entry, "behaviors");

                if (!list)
                {
                    continue;
                }

                if (!list->is_array())
                {
                    reader.Warn("'behaviors' deveria ser uma lista de nomes");
                    continue;
                }

                for (const Json& name : *list)
                {
                    if (!name.is_string())
                    {
                        continue;
                    }

                    const std::string behavior = name.get<std::string>();

                    if (!scene.IsBehaviorRegistered(behavior))
                    {
                        // Avisa uma vez por nome (o nome continua guardado no objeto).
                        if (unknown.insert(behavior).second)
                        {
                            reader.Warn("comportamento '" + behavior + "' nao registrado no codigo; ignorado");
                        }

                        item.object->AddBehaviorName(behavior);
                        continue;
                    }

                    scene.AddBehavior(*item.object, behavior);
                }
            }

            for (const Pending& item : created)
            {
                if (!item.object->GetParent())
                {
                    return item.object;
                }
            }

            return created.empty() ? nullptr : created.front().object;
        }

        bool ReadFile(const std::string& path, std::string& text)
        {
            if (!FileSystem::ReadTextFile(FileSystem::ResolvePath(path), text))
            {
                std::cerr << "Erro: arquivo nao encontrado: " << path << "\n";
                return false;
            }

            return true;
        }
    }

    // ================================================================
    // Ceu, nevoa e pos-processamento
    // ================================================================

    namespace
    {
        const char* SkyModeName(SkyMode mode)
        {
            switch (mode)
            {
            case SkyMode::Gradient: return "gradient";
            case SkyMode::Texture:  return "texture";
            case SkyMode::Physical: return "physical";
            default:                return "color";
            }
        }

        void SaveLook(const Scene& scene, Json& environment)
        {
            const SkySettings& sky = scene.GetSky();
            Json s;
            s["mode"] = SkyModeName(sky.mode);
            s["top"] = Vec(sky.topColor);
            s["horizon"] = Vec(sky.horizonColor);
            s["ground"] = Vec(sky.groundColor);
            s["sunDisk"] = sky.sunDisk;
            if (!sky.texturePath.empty()) s["texture"] = sky.texturePath;
            s["intensity"] = Num(sky.intensity);
            s["rotation"] = Num(sky.rotation);
            s["reflections"] = sky.reflections;
            if (sky.ambientFromSky)
            {
                s["ambientFromSky"] = true;
                s["skyLight"] = Num(sky.skyLight);
            }
            if (sky.mode == SkyMode::Physical)
            {
                s["timeOfDay"] = Num(sky.timeOfDay);
                s["timeSpeed"] = Num(sky.timeSpeed);
                s["sunAzimuth"] = Num(sky.sunAzimuth);
                s["sunMaxElevation"] = Num(sky.sunMaxElevation);
                s["turbidity"] = Num(sky.turbidity);
                s["clouds"] = Num(sky.clouds);
                s["cloudSpeed"] = Num(sky.cloudSpeed);
                s["stars"] = sky.stars;
                s["drivesSun"] = sky.drivesSun;
            }
            environment["sky"] = s;

            environment["shadows"] = {
                { "cascades", scene.GetShadows().cascades },
                { "distance", Num(scene.GetShadows().distance) }
            };

            const FogSettings& fog = scene.GetFog();
            environment["fog"] = {
                { "enabled", fog.enabled },
                { "color", Vec(fog.color) },
                { "start", Num(fog.start) },
                { "end", Num(fog.end) },
                { "affectsSky", fog.affectsSky }
            };

            const NavigationSettings& nav = scene.GetNavigationSettings();
            environment["navigation"] = {
                { "enabled", nav.enabled },
                { "cellSize", Num(nav.cellSize) },
                { "agentRadius", Num(nav.agentRadius) },
                { "agentHeight", Num(nav.agentHeight) },
                { "maxStep", Num(nav.maxStep) },
                { "maxSlope", Num(nav.maxSlope) },
                { "autoBounds", nav.autoBounds },
                { "boundsMin", Vec(nav.boundsMin) },
                { "boundsMax", Vec(nav.boundsMax) }
            };

            const PostProcessSettings& post = scene.GetPostProcess();
            environment["post"] = {
                { "exposure", Num(post.exposure) },
                { "bloom", post.bloom },
                { "bloomThreshold", Num(post.bloomThreshold) },
                { "bloomIntensity", Num(post.bloomIntensity) },
                { "antiAliasing", post.antiAliasing },
                { "contrast", Num(post.contrast) },
                { "saturation", Num(post.saturation) },
                { "tint", Vec(post.tint) },
                { "vignette", Num(post.vignette) },
                { "ssao", post.ssao },
                { "ssaoRadius", Num(post.ssaoRadius) },
                { "ssaoIntensity", Num(post.ssaoIntensity) }
            };
        }

        void LoadLook(Scene& scene, const Json& environment, AssetProvider& assets, Reader& reader)
        {
            // Cena sem estes campos (versao antiga) fica com o padrao.
            scene.GetSky() = SkySettings();
            scene.GetShadows() = ShadowSettings();
            scene.GetFog() = FogSettings();
            scene.GetPostProcess() = PostProcessSettings();

            if (const Json* sh = reader.Find(environment, "shadows"))
            {
                reader.ReadBool(*sh, "cascades", scene.GetShadows().cascades);
                reader.ReadFloat(*sh, "distance", scene.GetShadows().distance);
                scene.GetShadows().distance = std::clamp(scene.GetShadows().distance, 5.0f, 2000.0f);
            }

            if (const Json* s = reader.Find(environment, "sky"))
            {
                SkySettings& sky = scene.GetSky();
                std::string mode = "color";
                reader.ReadString(*s, "mode", mode);

                if (mode == "gradient") sky.mode = SkyMode::Gradient;
                else if (mode == "texture") sky.mode = SkyMode::Texture;
                else if (mode == "physical") sky.mode = SkyMode::Physical;
                else if (mode != "color") reader.Warn("ceu '" + mode + "' desconhecido (use color, gradient, texture ou physical)");

                reader.ReadVector(*s, "top", sky.topColor);
                reader.ReadVector(*s, "horizon", sky.horizonColor);
                reader.ReadVector(*s, "ground", sky.groundColor);
                reader.ReadBool(*s, "sunDisk", sky.sunDisk);
                reader.ReadString(*s, "texture", sky.texturePath);
                reader.ReadFloat(*s, "intensity", sky.intensity);
                reader.ReadFloat(*s, "rotation", sky.rotation);
                reader.ReadBool(*s, "reflections", sky.reflections);
                reader.ReadBool(*s, "ambientFromSky", sky.ambientFromSky);
                reader.ReadFloat(*s, "skyLight", sky.skyLight);
                reader.ReadFloat(*s, "timeOfDay", sky.timeOfDay);
                reader.ReadFloat(*s, "timeSpeed", sky.timeSpeed);
                reader.ReadFloat(*s, "sunAzimuth", sky.sunAzimuth);
                reader.ReadFloat(*s, "sunMaxElevation", sky.sunMaxElevation);
                reader.ReadFloat(*s, "turbidity", sky.turbidity);
                reader.ReadFloat(*s, "clouds", sky.clouds);
                reader.ReadFloat(*s, "cloudSpeed", sky.cloudSpeed);
                reader.ReadBool(*s, "stars", sky.stars);
                reader.ReadBool(*s, "drivesSun", sky.drivesSun);

                if (!sky.texturePath.empty())
                {
                    sky.texture = assets.LoadTexture(sky.texturePath, true);

                    if (!sky.texture)
                    {
                        reader.Warn("foto do ceu nao encontrada: " + sky.texturePath);
                    }
                }
            }

            if (const Json* f = reader.Find(environment, "fog"))
            {
                FogSettings& fog = scene.GetFog();
                reader.ReadBool(*f, "enabled", fog.enabled);
                reader.ReadVector(*f, "color", fog.color);
                reader.ReadFloat(*f, "start", fog.start);
                reader.ReadFloat(*f, "end", fog.end);
                reader.ReadBool(*f, "affectsSky", fog.affectsSky);
            }

            scene.GetNavigationSettings() = NavigationSettings();

            if (const Json* n = reader.Find(environment, "navigation"))
            {
                NavigationSettings& nav = scene.GetNavigationSettings();
                reader.ReadBool(*n, "enabled", nav.enabled);
                reader.ReadFloat(*n, "cellSize", nav.cellSize);
                reader.ReadFloat(*n, "agentRadius", nav.agentRadius);
                reader.ReadFloat(*n, "agentHeight", nav.agentHeight);
                reader.ReadFloat(*n, "maxStep", nav.maxStep);
                reader.ReadFloat(*n, "maxSlope", nav.maxSlope);
                reader.ReadBool(*n, "autoBounds", nav.autoBounds);
                reader.ReadVector(*n, "boundsMin", nav.boundsMin);
                reader.ReadVector(*n, "boundsMax", nav.boundsMax);
                nav.cellSize = std::max(0.05f, nav.cellSize);
            }

            if (const Json* p = reader.Find(environment, "post"))
            {
                PostProcessSettings& post = scene.GetPostProcess();
                reader.ReadFloat(*p, "exposure", post.exposure);
                reader.ReadBool(*p, "bloom", post.bloom);
                reader.ReadFloat(*p, "bloomThreshold", post.bloomThreshold);
                reader.ReadFloat(*p, "bloomIntensity", post.bloomIntensity);
                reader.ReadBool(*p, "antiAliasing", post.antiAliasing);
                reader.ReadFloat(*p, "contrast", post.contrast);
                reader.ReadFloat(*p, "saturation", post.saturation);
                reader.ReadVector(*p, "tint", post.tint);
                reader.ReadFloat(*p, "vignette", post.vignette);
                reader.ReadBool(*p, "ssao", post.ssao);
                reader.ReadFloat(*p, "ssaoRadius", post.ssaoRadius);
                reader.ReadFloat(*p, "ssaoIntensity", post.ssaoIntensity);
            }
        }
    }

    // ================================================================
    // Cenas
    // ================================================================

    std::string SceneSerializer::SaveSceneToString(const Scene& scene)
    {
        Json root;
        FileVersion::Stamp(root, SceneFormat);

        root["environment"] = {
            { "background", Vec(scene.GetBackgroundColor()) },
            { "ambient", Vec(scene.GetAmbientColor()) },
            { "gravity", Vec(scene.GetPhysics().GetGravity()) },
            { "shadowCenter", Vec(scene.GetShadowCenter()) },
            { "shadowRadius", Num(scene.GetShadowRadius()) }
        };

        SaveLook(scene, root["environment"]);

        const Camera& camera = scene.GetCamera();

        root["camera"] = {
            { "position", Vec(camera.GetPosition()) },
            { "rotation", Vec(ToDegrees(camera.GetRotation())) },
            { "fov", Num(camera.GetFOV()) },
            { "near", Num(camera.GetNearPlane()) },
            { "far", Num(camera.GetFarPlane()) }
        };

        const DirectionalLight& sun = scene.GetDirectionalLight();

        root["sun"] = {
            { "direction", Vec(sun.GetDirection()) },
            { "color", Vec(sun.GetColor()) },
            { "intensity", Num(sun.GetIntensity()) }
        };

        int customMeshes = 0;
        root["objects"] = SaveObjects(scene, nullptr, customMeshes);

        WarnCustomMeshes(customMeshes, "arquivo de cena");

        return ToText(root);
    }

    bool SceneSerializer::SaveScene(const Scene& scene, const std::string& path)
    {
        // Arquivo de outra versao: guarda o original antes de salvar por cima.
        const std::string backup = FileVersion::BackupBeforeOverwrite(path, FileVersion::CurrentVersion(SceneFormat));
        if (!backup.empty())
        {
            std::cout << "Original de outra versao guardado em " << backup << "\n";
        }

        if (!WriteFile(path, SaveSceneToString(scene)))
        {
            return false;
        }

        std::cout << "Cena salva: " << path << " (" << scene.GetGameObjectCount() << " objetos)\n";

        return true;
    }

    bool SceneSerializer::LoadSceneFromString(
        Scene& scene,
        const std::string& text,
        AssetProvider& assets,
        const std::string& label
    )
    {
        Reader reader;
        reader.label = label;

        Json root;

        // Arquivo invalido: a cena atual fica como esta.
        if (!Parse(text, SceneFormat, root, reader))
        {
            return false;
        }

        scene.Clear();

        if (const Json* environment = reader.Find(root, "environment"))
        {
            Vector3 background = scene.GetBackgroundColor();
            Vector3 ambient = scene.GetAmbientColor();
            Vector3 gravity = scene.GetPhysics().GetGravity();
            Vector3 shadowCenter = scene.GetShadowCenter();
            float shadowRadius = scene.GetShadowRadius();

            reader.ReadVector(*environment, "background", background);
            reader.ReadVector(*environment, "ambient", ambient);
            reader.ReadVector(*environment, "gravity", gravity);
            reader.ReadVector(*environment, "shadowCenter", shadowCenter);
            reader.ReadFloat(*environment, "shadowRadius", shadowRadius);

            scene.SetBackgroundColor(background);
            scene.SetAmbientColor(ambient);
            scene.GetPhysics().SetGravity(gravity);
            scene.SetShadowArea(shadowCenter, shadowRadius);

            LoadLook(scene, *environment, assets, reader);
        }
        else
        {
            scene.GetSky() = SkySettings();
            scene.GetShadows() = ShadowSettings();
            scene.GetFog() = FogSettings();
            scene.GetPostProcess() = PostProcessSettings();
        }

        if (const Json* c = reader.Find(root, "camera"))
        {
            Camera& camera = scene.GetCamera();

            Vector3 position = camera.GetPosition();
            Vector3 rotationDegrees = ToDegrees(camera.GetRotation());
            float fov = camera.GetFOV();
            float nearPlane = camera.GetNearPlane();
            float farPlane = camera.GetFarPlane();

            reader.ReadVector(*c, "position", position);
            reader.ReadVector(*c, "rotation", rotationDegrees);
            reader.ReadFloat(*c, "fov", fov);
            reader.ReadFloat(*c, "near", nearPlane);
            reader.ReadFloat(*c, "far", farPlane);

            camera.SetPosition(position);
            camera.SetRotation(ToRadians(rotationDegrees));
            camera.SetFOV(fov);

            if (nearPlane > 0.0f && farPlane > nearPlane)
            {
                camera.SetNearPlane(nearPlane);
                camera.SetFarPlane(farPlane);
            }
            else
            {
                reader.Warn("'near'/'far' da camera invalidos; mantidos os anteriores");
            }
        }

        if (const Json* s = reader.Find(root, "sun"))
        {
            DirectionalLight& sun = scene.GetDirectionalLight();

            Vector3 direction = sun.GetDirection();
            Vector3 color = sun.GetColor();
            float intensity = sun.GetIntensity();

            reader.ReadVector(*s, "direction", direction);
            reader.ReadVector(*s, "color", color);
            reader.ReadFloat(*s, "intensity", intensity);

            sun.SetDirection(direction);
            sun.SetColor(color);
            sun.SetIntensity(std::max(intensity, 0.0f));
        }

        scene.ApplySkyTime();   // ceu fisico: o sol segue a hora

        if (const Json* objects = reader.Find(root, "objects"))
        {
            CreateObjects(scene, *objects, assets, reader);
        }

        return true;
    }

    bool SceneSerializer::LoadScene(Scene& scene, const std::string& path, AssetProvider& assets)
    {
        std::string text;

        if (!ReadFile(path, text))
        {
            return false;
        }

        if (!LoadSceneFromString(scene, text, assets, path))
        {
            return false;
        }

        std::cout << "Cena carregada: " << path << " (" << scene.GetGameObjectCount() << " objetos)\n";

        return true;
    }

    // ================================================================
    // Prefabs
    // ================================================================

    std::string SceneSerializer::SavePrefabToString(const Scene& scene, const GameObject& root)
    {
        Json json;
        FileVersion::Stamp(json, PrefabFormat);

        int customMeshes = 0;
        json["objects"] = SaveObjects(scene, &root, customMeshes);

        WarnCustomMeshes(customMeshes, "prefab");

        return ToText(json);
    }

    bool SceneSerializer::SavePrefab(const Scene& scene, const GameObject& root, const std::string& path)
    {
        const std::string backup = FileVersion::BackupBeforeOverwrite(path, FileVersion::CurrentVersion(PrefabFormat));
        if (!backup.empty())
        {
            std::cout << "Original de outra versao guardado em " << backup << "\n";
        }

        if (!WriteFile(path, SavePrefabToString(scene, root)))
        {
            return false;
        }

        std::cout << "Prefab salvo: " << path << "\n";

        return true;
    }

    std::string SceneSerializer::SaveMaterialToString(const Material& material)
    {
        Json root;
        FileVersion::Stamp(root, "vertex-material");
        root["material"] = MaterialJson(material);
        return root.dump(2) + "\n";
    }

    bool SceneSerializer::LoadMaterialInto(Material& target, const std::string& text, AssetProvider& assets, const std::string& label)
    {
        Reader reader;
        reader.label = label;
        Json root;

        if (!Parse(text, "vertex-material", root, reader))
        {
            return false;
        }

        const Json* material = reader.Find(root, "material");

        if (!material || !material->is_object())
        {
            std::cerr << "Erro (" << label << "): sem 'material'.\n";
            return false;
        }

        // Comeca do padrao: o que o arquivo nao tem volta ao normal
        // (o shader fica: quem desenha e o renderer).
        Material fresh;
        fresh.SetShader(target.GetShader());
        target.CopyFrom(fresh);
        LoadMaterial(target, label, *material, assets, reader);
        target.SetAssetSource(std::string());   // quem liga ao arquivo e quem chama
        return true;
    }

    bool SceneSerializer::LoadMaterialFromString(GameObject& object, const std::string& text, AssetProvider& assets, const std::string& label)
    {
        return LoadMaterialInto(object.GetMaterial(), text, assets, label);
    }

    GameObject* SceneSerializer::InstantiatePrefabFromString(
        Scene& scene,
        const std::string& text,
        AssetProvider& assets,
        const std::string& label
    )
    {
        Reader reader;
        reader.label = label;

        Json root;

        if (!Parse(text, PrefabFormat, root, reader))
        {
            return nullptr;
        }

        const Json* objects = reader.Find(root, "objects");

        if (!objects || objects->empty())
        {
            std::cerr << "Erro (" << label << "): prefab sem objetos.\n";
            return nullptr;
        }

        return CreateObjects(scene, *objects, assets, reader);
    }

    GameObject* SceneSerializer::InstantiatePrefab(Scene& scene, const std::string& path, AssetProvider& assets)
    {
        std::string text;

        if (!ReadFile(path, text))
        {
            return nullptr;
        }

        return InstantiatePrefabFromString(scene, text, assets, path);
    }
}
