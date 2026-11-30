// Gerador do mapa de corrida da Vertex (etapa 2 de 2).
//
//   python3 Tools/corrida/gerar_dados.py /tmp/corrida Assets      (etapa 1)
//   Vertex_GerarCorrida /tmp/corrida <pasta do projeto da engine>  (esta)
//
// Le os dados da etapa 1 (relevo, pintura, vegetacao, tracado) e monta a
// cena Assets/Scenes/corrida.vscene usando a API da propria engine:
// terreno com 8 camadas, vegetacao, lago, pista (asfalto, zebras e
// guard-rail), largada, balizas, arquibancada, carro do jogador montado
// pelo Smart Setup, dois rivais com IA, HUD (.vui) e as regras da corrida.

#include "Scenes/Scene.h"
#include "Scenes/GameObject.h"
#include "Scenes/SceneSerializer.h"
#include "Scenes/Terrain.h"
#include "Renderer/SkyModel.h"
#include "Rendering/GltfLoader.h"
#include "Rendering/Model.h"
#include "UI/UILayout.h"
#include "SmartSetup.h"
#include <json.hpp>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;
using Json = nlohmann::json;
using namespace Vertex;

namespace
{
    constexpr float Pi = 3.14159265f;

    std::string ReadText(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        std::ostringstream text;
        text << file.rdbuf();
        return text.str();
    }

    template <typename T>
    std::vector<T> ReadRaw(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        file.seekg(0, std::ios::end);
        const size_t bytes = static_cast<size_t>(file.tellg());
        file.seekg(0);
        std::vector<T> data(bytes / sizeof(T));
        file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size() * sizeof(T)));
        return data;
    }

    // Igual ao AssetCache::SpawnModel, mas sem placa de video (so CPU):
    // uma parte por objeto filho, com a origem da malha para o arquivo.
    GameObject* SpawnModel(Scene& scene, const fs::path& root, const std::string& relative, const std::string& name)
    {
        static std::map<std::string, std::unique_ptr<Model>> cache;
        auto& model = cache[relative];

        if (!model)
        {
            model = std::make_unique<Model>();
            if (!GltfLoader::Load((root / relative).string(), *model))
            {
                std::cerr << "Erro: nao carregou " << relative << "\n";
                return nullptr;
            }
        }

        GameObject& parent = scene.CreateGameObject(name.c_str());

        for (size_t i = 0; i < model->parts.size(); ++i)
        {
            const ModelPart& part = model->parts[i];
            GameObject& child = scene.CreateGameObject((name + "/" + part.name).c_str());
            child.SetParent(&parent);
            child.SetMesh(part.mesh, MeshSource::FromModel(relative, part.name, static_cast<int>(i)));
            Material& material = child.GetMaterial();
            material.SetBaseColor(part.baseColor);
            material.SetMetallic(part.metallic);
            material.SetRoughness(part.roughness);
            auto asset = [](const std::string& path) { return path.empty() ? path : "Assets/Textures/" + fs::path(path).filename().string(); };
            if (!part.texturePath.empty()) material.SetTextureSource(asset(part.texturePath));
            MaterialSurface& surface = material.GetSurface();
            if (!part.normalTexturePath.empty()) surface.normalMap.source = asset(part.normalTexturePath);
            surface.emissionColor = part.emissive;
            surface.emissionStrength = part.emissiveStrength * (part.emissive.LengthSquared() > 0.0f ? 2.5f : 1.0f);
            surface.doubleSided = part.doubleSided;
        }

        return &parent;
    }

    GameObject& Box(Scene& scene, const char* name, const Vector3& position, const Vector3& halfSize, const Vector3& color, float yaw = 0.0f,
                    GameObject* parent = nullptr, bool collider = true)
    {
        GameObject& o = scene.CreateGameObject(name);
        o.SetPrimitive(MeshSource::Cube());
        o.GetTransform().position = position;
        o.GetTransform().scale = halfSize;   // cubo da engine vai de -1 a 1
        o.GetTransform().rotation = Vector3(0.0f, yaw, 0.0f);
        o.GetMaterial().SetBaseColor(color);
        o.GetMaterial().SetRoughness(0.8f);
        if (parent) o.SetParent(parent);
        if (collider) o.SetBoxCollider(Vector3(1.0f, 1.0f, 1.0f));
        return o;
    }

    Vector3 V3(const Json& j) { return Vector3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()); }

    void SetParam(GameObject& object, const std::string& mechanic, const std::string& key, MechanicValue value)
    {
        for (Mechanic& m : object.GetMechanics()) if (m.type == mechanic) m.params[key] = std::move(value);
    }

    // Carro: modelo + Smart Setup (o mesmo que o editor faz ao soltar o modelo).
    GameObject* BuildCar(Scene& scene, const fs::path& root, const std::string& name, const Vector3& at, float yaw, const Vector3* paint, bool player)
    {
        GameObject* model = SpawnModel(scene, root, "Assets/Models/carro_esportivo.gltf", name == "Carro" ? "carro_esportivo" : name + " modelo");
        if (!model) return nullptr;
        model->GetTransform().position = at;

        if (paint)
        {
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                GameObject* o = scene.GetGameObject(i);
                if (o->GetParent() != model) continue;
                const std::string part = o->GetName();
                if (part.find("Carroceria") != std::string::npos || part.find("Teto") != std::string::npos || part.find("Retrovisor") != std::string::npos)
                    o->GetMaterial().SetBaseColor(*paint);
            }
        }

        const VertexEditor::SmartAnalysis analysis = VertexEditor::AnalyzeObject(scene, *model);
        if (analysis.wheelIds.size() != 4u)
        {
            std::cerr << "Erro: o Smart Setup achou " << analysis.wheelIds.size() << " rodas no carro\n";
            return nullptr;
        }

        VertexEditor::VehicleOptions options = VertexEditor::DefaultVehicleOptions(analysis);
        options.name = name;
        options.mass = 1250.0f;
        options.enginePower = 720.0f;
        options.maxSteer = 32.0f;
        options.suspension = 0.30f;
        options.fourWheelDrive = true;
        options.addCamera = player;
        options.cameraDistance = 7.0f;
        options.showSpeedometer = player;

        GameObject* car = VertexEditor::ApplyVehicle(scene, *model, analysis, options);
        if (!car) return nullptr;

        car->GetTransform().rotation.y = yaw;
        car->GetVehicle().brakeTorque = 3200.0f;

        if (player)
        {
            SetParam(*car, "Controle de Veículo", "somMotor", std::string("Assets/Sounds/motor.wav"));
            SetParam(*car, "Controle de Veículo", "somPneu", std::string("Assets/Sounds/pneu.wav"));
            SetParam(*car, "Controle de Veículo", "alturaQueda", -50.0f);
        }
        else
        {
            car->GetMechanics().clear();                 // sem teclado: quem dirige e a IA
            car->SetScript("Assets/Scripts/PilotoIA.lua");
        }

        return car;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::cout << "uso: Vertex_GerarCorrida <pasta dos dados> <pasta da engine (com Assets/)>\n";
        return 1;
    }

    const fs::path data = argv[1];
    const fs::path root = argv[2];
    const Json plan = Json::parse(ReadText(data / "plan.json"));
    const Json route = Json::parse(ReadText(data / "route.json"));
    const int res = plan["res"].get<int>();
    const float size = plan["size"].get<float>();
    const float water = plan["water"].get<float>();

    Scene scene;

    // ---------------------------------------------------------------- terreno
    GameObject& terrainObject = scene.CreateGameObject("Terreno");
    Terrain& terrain = terrainObject.AddTerrain(res, size, plan["maxHeight"].get<float>());
    terrain.heights = ReadRaw<float>(data / "heights.f32");

    struct LayerDef { const char* texture; const char* normal; float tiling; Vector3 tint; };
    const LayerDef layers[8] = {
        { "Assets/Textures/grama.png", "", 6.0f, Vector3(0.82f, 0.95f, 0.72f) },
        { "Assets/Textures/grama.png", "", 7.0f, Vector3(1.05f, 0.95f, 0.62f) },     // grama seca
        { "Assets/Textures/terra.png", "Assets/Textures/terra_normal.png", 5.0f, Vector3(1.0f, 1.0f, 1.0f) },
        { "Assets/Textures/pedra.png", "Assets/Textures/pedra_normal.png", 9.0f, Vector3(0.95f, 0.95f, 0.95f) },
        { "Assets/Textures/areia.png", "", 6.0f, Vector3(1.0f, 0.97f, 0.9f) },
        { "Assets/Textures/cascalho.png", "Assets/Textures/cascalho_normal.png", 3.0f, Vector3(0.95f, 0.93f, 0.9f) },
        { "Assets/Textures/neve.png", "", 10.0f, Vector3(1.0f, 1.0f, 1.0f) },
        { "Assets/Textures/terra.png", "Assets/Textures/terra_normal.png", 6.0f, Vector3(0.6f, 0.58f, 0.5f) },      // terra escura (mata)
    };

    for (const LayerDef& def : layers)
    {
        const int index = terrain.AddLayer(def.texture, def.tiling);
        if (index < 0) { std::cerr << "Erro: camada nao entrou\n"; return 1; }
        terrain.layers[static_cast<size_t>(index)].normalMap = def.normal;
        terrain.layers[static_cast<size_t>(index)].tint = def.tint;
    }

    terrain.EnsureSplat();
    const std::vector<unsigned char> splat = ReadRaw<unsigned char>(data / "splat.u8");
    if (splat.size() != terrain.splat.size()) { std::cerr << "Erro: pintura com tamanho errado\n"; return 1; }
    terrain.splat = splat;
    terrain.heightBlend = 0.55f;
    terrain.antiTiling = true;
    terrain.TouchSplat();

    // Vegetacao: grama, grama seca, flores, pinheiros, arvores, arbustos, pedras.
    const Terrain::FoliageShape shapes[7] = { Terrain::FoliageShape::Grass, Terrain::FoliageShape::Grass, Terrain::FoliageShape::Flower,
                                              Terrain::FoliageShape::Pine, Terrain::FoliageShape::Tree, Terrain::FoliageShape::Bush,
                                              Terrain::FoliageShape::Rock };
    for (Terrain::FoliageShape shape : shapes) terrain.AddFoliageType(shape);
    terrain.foliageTypes[0].name = "Grama";
    terrain.foliageTypes[0].tint = Vector3(0.75f, 0.95f, 0.6f);
    terrain.foliageTypes[0].drawDistance = 75.0f;
    terrain.foliageTypes[1].name = "Grama seca";
    terrain.foliageTypes[1].tint = Vector3(1.05f, 0.92f, 0.55f);
    terrain.foliageTypes[1].drawDistance = 75.0f;
    terrain.foliageTypes[2].drawDistance = 60.0f;
    terrain.foliageTypes[3].drawDistance = 420.0f;
    terrain.foliageTypes[4].drawDistance = 420.0f;
    terrain.foliageTypes[5].drawDistance = 160.0f;
    // LOD: longe, arvores e arbustos viram impostores (fotos com luz e sombra).
    terrain.foliageTypes[3].impostorDistance = 70.0f;
    terrain.foliageTypes[4].impostorDistance = 70.0f;
    terrain.foliageTypes[5].impostorDistance = 45.0f;
    terrain.foliageTypes[6].drawDistance = 260.0f;
    terrain.foliageTypes[6].collision = true;
    terrain.foliageTypes[6].collisionRadius = 0.6f;
    terrain.foliageTypes[6].collisionHeight = 1.0f;

    const std::vector<float> foliage = ReadRaw<float>(data / "foliage.f32");
    for (size_t i = 0; i + 4 < foliage.size(); i += 5)
    {
        Terrain::FoliageInstance instance;
        instance.type = static_cast<std::uint8_t>(foliage[i]);
        instance.x = foliage[i + 1];
        instance.z = foliage[i + 2];
        instance.rotation = foliage[i + 3];
        instance.scale = foliage[i + 4];
        terrain.foliage.push_back(instance);
    }
    terrain.TouchFoliage();
    terrainObject.RebuildTerrainMesh();
    terrainObject.SetMeshCollider();
    terrainObject.GetMaterial().SetRoughness(0.95f);

    // ---------------------------------------------------------------- lago
    GameObject& lake = scene.CreateGameObject("Lago");
    Water& waterSettings = lake.AddWater(plan["lake"][2].get<float>());
    lake.GetTransform().position = Vector3(plan["lake"][0].get<float>(), water, plan["lake"][1].get<float>());
    waterSettings.shallowColor = Vector3(0.12f, 0.45f, 0.48f);
    waterSettings.deepColor = Vector3(0.02f, 0.09f, 0.16f);
    waterSettings.clarity = 3.0f;
    waterSettings.waveHeight = 0.08f;
    waterSettings.waveScale = 9.0f;
    waterSettings.reflection = 1.0f;
    waterSettings.foam = 0.4f;
    lake.RebuildWaterMesh();
    lake.SetCastShadows(false);

    // ---------------------------------------------------------------- pista
    const char* trackParts[3][2] = { { "Assets/Models/pista_asfalto.gltf", "Pista" }, { "Assets/Models/pista_zebras.gltf", "Zebras" },
                                     { "Assets/Models/pista_guardrail.gltf", "Guard-rail" } };
    for (const auto& part : trackParts)
    {
        GameObject* track = SpawnModel(scene, root, part[0], part[1]);
        if (!track) return 1;
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            GameObject* o = scene.GetGameObject(i);
            if (o->GetParent() == track)
            {
                o->SetMeshCollider();
                o->GetBody().friction = std::string(part[1]) == "Guard-rail" ? 0.2f : 1.0f;
                o->SetCastShadows(std::string(part[1]) == "Guard-rail");
            }
        }
    }

    // Largada: portico quadriculado e a faixa na pista.
    const Json& start = plan["start"];
    const Vector3 startPos = V3(start["pos"]);
    const float startYaw = start["yaw"].get<float>();
    const Vector3 left(start["left"][0].get<float>(), 0.0f, start["left"][1].get<float>());
    const float roadHalf = plan["roadHalf"].get<float>();
    GameObject& gantry = scene.CreateGameObject("Pórtico de largada");
    gantry.GetTransform().position = startPos;
    gantry.GetTransform().rotation = Vector3(0.0f, startYaw, 0.0f);
    for (int side = -1; side <= 1; side += 2)
    {
        GameObject& pole = Box(scene, side < 0 ? "Pilar D" : "Pilar E", Vector3(side * (roadHalf + 1.2f), 3.2f, 0.0f), Vector3(0.25f, 3.6f, 0.25f),
                               Vector3(0.85f, 0.85f, 0.88f), 0.0f, &gantry);
        pole.GetMaterial().SetMetallic(0.6f);
        pole.GetMaterial().SetRoughness(0.35f);
    }
    GameObject& beam = Box(scene, "Faixa de chegada", Vector3(0.0f, 6.4f, 0.0f), Vector3(roadHalf + 1.5f, 0.7f, 0.2f), Vector3(1, 1, 1), 0.0f, &gantry, false);
    beam.GetMaterial().SetTextureSource("Assets/Textures/checker.png");
    beam.GetMaterial().GetSurface().tilingU = 8.0f;
    beam.GetMaterial().GetSurface().tilingV = 1.0f;
    GameObject& line = Box(scene, "Linha de chegada", Vector3(0.0f, 0.065f, 0.0f), Vector3(roadHalf, 0.01f, 0.6f), Vector3(1, 1, 1), 0.0f, &gantry, false);
    line.GetMaterial().SetTextureSource("Assets/Textures/checker.png");
    line.GetMaterial().GetSurface().tilingU = 10.0f;
    line.GetMaterial().GetSurface().tilingV = 1.0f;
    line.SetCastShadows(false);
    // Paineis luminosos no portico.
    for (int side = -1; side <= 1; side += 2)
    {
        GameObject& light = Box(scene, "Luz de largada", Vector3(side * 2.0f, 5.45f, -0.25f), Vector3(0.8f, 0.18f, 0.05f), Vector3(0.2f, 1.0f, 0.3f), 0.0f, &gantry, false);
        light.GetMaterial().GetSurface().emissionColor = Vector3(0.2f, 1.0f, 0.35f);
        light.GetMaterial().GetSurface().emissionStrength = 3.0f;
    }

    // Arquibancada ao lado da largada.
    GameObject& stand = scene.CreateGameObject("Arquibancada");
    stand.GetTransform().position = startPos + left * (roadHalf + 14.0f) + Vector3(0.0f, -0.3f, 0.0f);
    stand.GetTransform().rotation = Vector3(0.0f, startYaw, 0.0f);
    for (int step = 0; step < 6; ++step)
    {
        Box(scene, "Degrau", Vector3(step * 1.6f, 0.4f + step * 0.55f, 0.0f), Vector3(0.8f, 0.4f + step * 0.55f, 18.0f), Vector3(0.62f, 0.62f, 0.64f), 0.0f, &stand);
        // torcida: blocos coloridos
        for (int k = -16; k <= 16; k += 2)
        {
            const float hue = std::fmod(static_cast<float>((k + 20) * 37 + step * 53), 100.0f) / 100.0f;
            const Vector3 color(0.4f + 0.6f * std::fabs(std::sin(hue * 6.0f)), 0.3f + 0.6f * std::fabs(std::sin(hue * 4.0f + 1.0f)),
                                0.3f + 0.6f * std::fabs(std::sin(hue * 5.0f + 2.0f)));
            if ((k * 7 + step * 3) % 5 == 0) continue;
            Box(scene, "Torcedor", Vector3(step * 1.6f, 1.1f + step * 1.1f, static_cast<float>(k)), Vector3(0.22f, 0.32f, 0.22f), color, 0.0f, &stand, false);
        }
    }
    Box(scene, "Cobertura", Vector3(5.0f, 8.6f, 0.0f), Vector3(5.5f, 0.12f, 18.5f), Vector3(0.85f, 0.15f, 0.12f), 0.0f, &stand, false);
    for (int k = -1; k <= 1; ++k)
        Box(scene, "Coluna", Vector3(9.8f, 4.3f, k * 16.0f), Vector3(0.15f, 4.3f, 0.15f), Vector3(0.8f, 0.8f, 0.82f), 0.0f, &stand);

    // Balizas brancas com refletor nas margens.
    GameObject& posts = scene.CreateGameObject("Balizas");
    int postIndex = 0;
    for (const Json& p : plan["poles"])
    {
        const Vector3 at = V3(p);
        GameObject& post = Box(scene, ("Baliza " + std::to_string(++postIndex)).c_str(), at + Vector3(0.0f, 0.5f, 0.0f), Vector3(0.07f, 0.55f, 0.07f),
                               Vector3(0.92f, 0.92f, 0.9f), 0.0f, &posts, false);
        post.SetCastShadows(false);
    }

    // Placas de patrocinio nas retas: quadro escuro com faixas luminosas, em dois postes.
    for (int k = 0; k < 3; ++k)
    {
        const Json& cp = plan["checkpoints"][static_cast<size_t>(2 + k * 3)];
        const float yaw = cp[3].get<float>();
        const Vector3 side(std::cos(yaw), 0.0f, -std::sin(yaw));   // esquerda da pista
        GameObject& sign = scene.CreateGameObject(("Placa " + std::to_string(k + 1)).c_str());
        sign.GetTransform().position = V3(cp) + side * (roadHalf + 9.0f);
        sign.GetTransform().rotation = Vector3(0.0f, yaw - Pi * 0.5f - 0.6f, 0.0f);   // +Z local olha para a pista, virado para quem vem
        Box(scene, "Quadro", Vector3(0.0f, 3.4f, 0.0f), Vector3(3.4f, 1.3f, 0.1f), Vector3(0.05f, 0.08f, 0.16f), 0.0f, &sign);
        const Vector3 colors[3] = { Vector3(0.2f, 0.85f, 1.0f), Vector3(1.0f, 0.55f, 0.1f), Vector3(0.4f, 1.0f, 0.4f) };
        for (int band = 0; band < 2; ++band)
        {
            GameObject& glow = Box(scene, "Faixa", Vector3(0.0f, 3.0f + band * 0.8f, 0.12f), Vector3(3.0f - band * 0.9f, 0.16f, 0.02f),
                                   colors[(k + band) % 3], 0.0f, &sign, false);
            glow.GetMaterial().GetSurface().emissionColor = colors[(k + band) % 3];
            glow.GetMaterial().GetSurface().emissionStrength = 1.6f;
            glow.SetCastShadows(false);
        }
        for (int k2 = -1; k2 <= 1; k2 += 2)
            Box(scene, "Poste", Vector3(2.6f * static_cast<float>(k2), 1.1f, -0.25f), Vector3(0.12f, 1.1f, 0.12f), Vector3(0.45f, 0.46f, 0.48f), 0.0f, &sign);
    }

    // ---------------------------------------------------------------- corrida
    GameObject& race = scene.CreateGameObject("Corrida");
    race.SetScript("Assets/Scripts/Corrida.lua");
    race.SetProperty("voltas", 3.0f);
    race.SetProperty("agua", water);
    int cpIndex = 0;
    for (const Json& cp : plan["checkpoints"])
    {
        GameObject& marker = scene.CreateGameObject(("Checkpoint " + std::to_string(++cpIndex)).c_str());
        marker.GetTransform().position = V3(cp);
        marker.GetTransform().rotation = Vector3(0.0f, cp[3].get<float>(), 0.0f);
        marker.SetParent(&race);
    }

    // Dados da rota para a IA (Game.data.rota), num script gerado.
    {
        std::ostringstream lua;
        lua << "-- Gerado por Tools/corrida (Vertex_GerarCorrida): rota da IA. Nao edite.\n"
            << "local CorridaDados = { props = {} }\n\nlocal rota = {\n";
        for (const Json& q : route)
        {
            char line[160];
            std::snprintf(line, sizeof(line), "    { x = %.2f, y = %.2f, z = %.2f, v = %.1f },\n", q["x"].get<float>(), q["y"].get<float>(),
                          q["z"].get<float>(), q["v"].get<float>());
            lua << line;
        }
        lua << "}\n\nfunction CorridaDados:Start()\n    Game.data.rota = rota\n    Game.data.agua = " << water << "\nend\n\nreturn CorridaDados\n";
        std::ofstream(root / "Assets/Scripts/CorridaDados.lua") << lua.str();
        race.SetScript("Assets/Scripts/Corrida.lua");
        GameObject& routeObject = scene.CreateGameObject("Rota da IA");
        routeObject.SetScript("Assets/Scripts/CorridaDados.lua");
        routeObject.SetParent(&race);
    }

    // Carros: jogador (vermelho) e dois rivais (azul e amarelo) no grid.
    const Json& grid = plan["grid"];
    const Vector3 blue(0.05f, 0.18f, 0.7f), yellow(0.9f, 0.62f, 0.05f);
    GameObject* player = BuildCar(scene, root, "Carro", V3(grid[0]) + Vector3(0.0f, 0.05f, 0.0f), plan["gridYaw"][0].get<float>(), nullptr, true);
    GameObject* rival1 = BuildCar(scene, root, "Rival 1", V3(grid[1]) + Vector3(0.0f, 0.05f, 0.0f), plan["gridYaw"][1].get<float>(), &blue, false);
    GameObject* rival2 = BuildCar(scene, root, "Rival 2", V3(grid[2]) + Vector3(0.0f, 0.05f, 0.0f), plan["gridYaw"][2].get<float>(), &yellow, false);
    if (!player || !rival1 || !rival2) return 1;
    if (rival2) rival2->SetProperty("ritmo", 0.84f);

    // Camera atras do carro.
    if (GameObject* camera = scene.FindGameObject("Câmera do jogador"))
    {
        SetParam(*camera, "Câmera em terceira pessoa", "seguirAtras", true);
        SetParam(*camera, "Câmera em terceira pessoa", "giroAtras", 3.5f);
        SetParam(*camera, "Câmera em terceira pessoa", "distancia", 6.5f);
        SetParam(*camera, "Câmera em terceira pessoa", "alturaOlhar", 1.1f);
        SetParam(*camera, "Câmera em terceira pessoa", "inclinacao", 11.0f);
        SetParam(*camera, "Câmera em terceira pessoa", "suavidade", 9.0f);
        SetParam(*camera, "Câmera em terceira pessoa", "maxDistancia", 16.0f);
    }

    // ---------------------------------------------------------------- HUD (.vui)
    {
        UILayout hud;
        auto text = [&hud](const char* name, UIAnchor anchor, float x, float y, float w, float h, const char* value, float size, UITextAlign align,
                           Color color = Color(1, 1, 1, 1))
        {
            UIElement e;
            e.name = name; e.type = UIElementType::Text; e.anchor = anchor;
            e.x = x; e.y = y; e.width = w; e.height = h; e.text = value; e.textSize = size; e.align = align; e.color = color;
            hud.elements.push_back(e);
        };
        UIElement panel;
        panel.name = "Fundo"; panel.type = UIElementType::Panel; panel.anchor = UIAnchor::TopLeft;
        panel.x = 16; panel.y = 16; panel.width = 330; panel.height = 150; panel.background = Color(0.03f, 0.04f, 0.07f, 0.62f);
        hud.elements.push_back(panel);
        text("Volta", UIAnchor::TopLeft, 32, 22, 300, 40, "VOLTA 1/3", 30, UITextAlign::Left, Color(1.0f, 0.85f, 0.3f, 1));
        text("Tempo", UIAnchor::TopLeft, 32, 60, 300, 46, "0:00.00", 40, UITextAlign::Left);
        text("Melhor", UIAnchor::TopLeft, 32, 106, 300, 26, "MELHOR  --:--.--", 20, UITextAlign::Left, Color(0.75f, 0.85f, 1.0f, 1));
        text("Ultima", UIAnchor::TopLeft, 32, 132, 300, 26, "ÚLTIMA  --:--.--", 20, UITextAlign::Left, Color(0.75f, 0.85f, 1.0f, 1));
        UIElement posPanel = panel;
        posPanel.name = "Fundo posição"; posPanel.anchor = UIAnchor::TopRight; posPanel.x = -16; posPanel.y = 16; posPanel.width = 208; posPanel.height = 52;
        hud.elements.push_back(posPanel);
        text("Posicao", UIAnchor::TopRight, -24, 20, 190, 44, "1º / 3", 34, UITextAlign::Right, Color(1.0f, 0.85f, 0.3f, 1));
        UIElement map;
        map.name = "Mapa"; map.type = UIElementType::Image; map.anchor = UIAnchor::TopRight;
        map.x = -20; map.y = 74; map.width = 200; map.height = 200; map.image = "Assets/Textures/corrida_mapa.png";
        hud.elements.push_back(map);
        text("Contagem", UIAnchor::Center, 0, -120, 900, 140, "3", 120, UITextAlign::Center, Color(1.0f, 0.9f, 0.3f, 1));
        text("Aviso", UIAnchor::Center, 0, -20, 1000, 60, "", 40, UITextAlign::Center, Color(1.0f, 0.35f, 0.3f, 1));
        text("Ajuda", UIAnchor::Bottom, 0, -14, 1100, 28,
             "W/S acelerar e frear  ·  A/D virar  ·  Espaço freio de mão  ·  R desvirar  ·  Backspace voltar à pista", 18, UITextAlign::Center,
             Color(1, 1, 1, 0.75f));
        fs::create_directories(root / "Assets/Telas");
        std::ofstream(root / "Assets/Telas/corrida_hud.vui") << hud.SaveToString();
        GameObject& screen = scene.CreateGameObject("Tela: corrida_hud");
        screen.SetUIScreen("Assets/Telas/corrida_hud.vui");
    }

    // ---------------------------------------------------------------- salvar com o ambiente
    const Vector3 forward(start["forward"][0].get<float>(), 0.0f, start["forward"][1].get<float>());
    Camera camera;
    camera.SetPosition(startPos - forward * 12.0f + Vector3(0.0f, 4.0f, 0.0f));
    camera.LookAt(startPos + Vector3(0.0f, 1.0f, 0.0f));
    scene.SetCamera(camera);

    Json json = Json::parse(SceneSerializer::SaveSceneToString(scene));
    json["environment"] = {
        { "background", { 0.62, 0.74, 0.88 } },
        { "ambient", { 0.42, 0.45, 0.52 } },
        { "gravity", { 0, -9.81, 0 } },
        { "shadowCenter", { 0, 0, 0 } },
        { "shadowRadius", 40 },
        { "shadows", { { "cascades", true }, { "distance", 170 } } },
        { "sky", { { "mode", "physical" }, { "top", { 0.16, 0.36, 0.75 } }, { "horizon", { 0.80, 0.86, 0.93 } }, { "ground", { 0.30, 0.32, 0.26 } },
                   { "sunDisk", true }, { "intensity", 1.0 }, { "rotation", 0 }, { "reflections", true },
                   { "ambientFromSky", true }, { "skyLight", 1.0 },
                   { "timeOfDay", 16.0 }, { "timeSpeed", 0.0 }, { "sunAzimuth", -35.0 }, { "sunMaxElevation", 55.0 }, { "turbidity", 2.5 },
                   { "clouds", 0.4 }, { "cloudSpeed", 1.0 }, { "stars", true }, { "drivesSun", true } } },
        { "fog", { { "enabled", true }, { "color", { 0.78, 0.84, 0.92 } }, { "start", 220 }, { "end", 950 }, { "affectsSky", true } } },
        { "post", { { "exposure", 1.05 }, { "bloom", true }, { "bloomThreshold", 1.15 }, { "bloomIntensity", 0.28 }, { "antiAliasing", true },
                    { "contrast", 1.06 }, { "saturation", 1.08 }, { "tint", { 1.0, 0.99, 0.96 } }, { "vignette", 0.22 },
                    { "ssao", true }, { "ssaoRadius", 0.8 }, { "ssaoIntensity", 1.0 } } },
    };
    // Sol na hora do ceu fisico (o mesmo que a engine poe ao abrir a cena).
    SkySettings sky;
    sky.mode = SkyMode::Physical;
    sky.timeOfDay = 16.0f;
    sky.sunAzimuth = -35.0f;
    sky.sunMaxElevation = 55.0f;
    sky.turbidity = 2.5f;
    const SunState sun = SkyModel::ComputeSun(sky);
    json["sun"]["direction"] = { sun.direction.x, sun.direction.y, sun.direction.z };
    json["sun"]["color"] = { sun.color.x, sun.color.y, sun.color.z };
    json["sun"]["intensity"] = sun.intensity;

    const fs::path out = root / "Assets/Scenes/corrida.vscene";
    std::ofstream(out) << json.dump(1) << "\n";
    std::cout << "Cena gerada: " << out.string() << " (" << scene.GetGameObjectCount() << " objetos, " << terrain.foliage.size()
              << " plantas, pista de " << static_cast<int>(plan["length"].get<float>()) << " m)\n";
    return 0;
}
