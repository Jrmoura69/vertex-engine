/*
    Testes automaticos (sem abrir janela): hierarquia, fisica,
    carregadores de modelo, texto UTF-8, audio, controle,
    configuracoes JSON, ECS e cenas/prefabs em arquivo.

    Compile o alvo "Vertex_Tests" e execute: ele imprime o resultado
    de cada cenario e termina com "todos os testes passaram".
    Rode depois de mexer em Engine/Physics ou Engine/Scenes.
*/
#include "Scenes/Scene.h"
#include "Scenes/FoliageMeshes.h"
#include "Rendering/GltfLoader.h"
#include "Rendering/ObjLoader.h"
#include "UI/Font.h"
#include "Audio/AudioSystem.h"
#include "Core/FileSystem.h"
#include "Core/Engine.h"
#include <SDL3_image/SDL_image.h>
#include "Scenes/SceneSerializer.h"
#include "Scenes/Prefabs.h"
#include "Renderer/SkyModel.h"
#include "Rendering/MeshSimplify.h"
#include "Scripting/Reactions.h"
#include "Scenes/Timeline.h"
#include "Scenes/Tween.h"
#include "Scenes/Locomotion.h"
#include "Animation/Humanoid.h"
#include "RHI/RHI.h"
#include "RHI/ShaderReflection.h"
#ifdef VERTEX_VULKAN
#include "RHI/Vulkan/VulkanContext.h"
#include "RHI/Vulkan/VulkanDevice.h"
#include <vk_mem_alloc.h>
#endif
#include "Rendering/Texture.h"
#include "Rendering/RenderTarget.h"
#include "Math/Easing.h"
#include "UI/UILayout.h"
#include "Core/Profiler.h"
#include "Scripting/VisualScript.h"
#include "UI/UIRenderer.h"
#include "Debug/TransformGizmo.h"
#include "Debug/DebugUI.h"
#include "Math/Frustum.h"
#include "Renderer/Renderer.h"
#include <imgui.h>
#include "Scripting/ScriptSystem.h"
#include "UI/UIWidgets.h"
#include "Core/ScenePreloader.h"
#include "Core/AssetCache.h"
#include "UndoStack.h"
#include "GameExporter.h"
#include "Core/AssetPack.h"
#include "Core/FileVersion.h"
#include "Core/Version.h"
#include "Core/GameManifest.h"
#include "EditorProject.h"
#include "Autosave.h"
#include "GuideDocument.h"
#include "TouchGestures.h"
#include "EditorHub.h"
#include "EditorPicking.h"
#include "MaterialDocument.h"
#include "SmartSetup.h"
#include "Framework/VertexUI.h"
#include "Framework/VxPalette.h"
#include "EditorConsole.h"
#include <chrono>
#include <filesystem>
#if !defined(_WIN32)
#include <unistd.h>
#endif
#include "Rendering/Model.h"
#include <map>
#include <memory>
#include <SDL3/SDL.h>
#include "Input/Input.h"
#include "Core/Settings.h"
#include <entt/entt.hpp>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <string>
#include <cassert>
#include <cmath>
#include <iostream>
using namespace Vertex;
#define CHECK(c) do { if(!(c)) { std::cout << "FALHOU linha " << __LINE__ << ": " #c "\n"; fails++; } } while(0)
int fails = 0;
static void Run(Scene& s, float seconds, float dt = 1.0f/60.0f){ for(float t=0;t<seconds;t+=dt) s.Update(dt); }
int main(){
  std::cout << "Fisica: " << PhysicsWorld::GetBackendName() << "\n";
  { // 0. hierarquia pai/filho
  Scene s;
  GameObject& a = s.CreateGameObject("A");
  GameObject& b = s.CreateGameObject("B"); b.SetParent(&a);
  GameObject& c = s.CreateGameObject("C"); c.SetParent(&b);
  GameObject& d = s.CreateGameObject("D");
  a.SetParent(&c); CHECK(a.GetParent()==nullptr); // ciclo recusado
  a.GetTransform().SetPosition({10,0,0});
  a.GetTransform().SetRotation({0, Radians(90), 0});
  a.GetTransform().SetScale({2,2,2});
  b.GetTransform().SetPosition({0,0,-1}); // 1 a frente de A (local) -> escala 2, girado 90
  Vector3 w = b.GetWorldPosition();
    CHECK(std::fabs(w.x-8)<1e-4 && std::fabs(w.z)<1e-4);
  a.SetActive(false); CHECK(!c.IsActiveInHierarchy() && d.IsActiveInHierarchy());
  CHECK(s.DestroyGameObject(&a)); CHECK(s.GetGameObjectCount()==1);
  CHECK(s.FindGameObject("D") && !s.FindGameObject("C"));
  std::cout << "0 hierarquia ok\n";
  }
  { // 1. esfera cai, quica e para no chao
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({20,0.5f,20},{0,-0.5f,0});
    GameObject& ball = s.CreateGameObject("Ball"); ball.SetSphereCollider(0.5f); ball.SetBodyType(BodyType::Dynamic);
    ball.GetTransform().SetPosition({0,5,0}); ball.GetBody().restitution = 0.5f;
    int enters=0; ball.SetOnCollisionEnter([&](GameObject&, GameObject& o){ if(&o==&floor) enters++; });
    float maxAfterFirst = 0; bool hit=false;
    for(int i=0;i<600;i++){ s.Update(1/60.f); float y=ball.GetTransform().position.y; if(enters>0) hit=true; if(hit) maxAfterFirst=std::max(maxAfterFirst,y);} 
    float y = ball.GetTransform().position.y;
    std::cout << "1 bola y=" << y << " quique max=" << maxAfterFirst << " contatos=" << enters << " vel=" << ball.GetBody().velocity.Length() << "\n";
    CHECK(std::fabs(y-0.5f) < 0.02f); CHECK(ball.GetBody().grounded); CHECK(maxAfterFirst > 1.2f && maxAfterFirst < 2.2f); CHECK(enters >= 2);
    CHECK(ball.GetBody().velocity.Length() < 0.3f);
  }
  { // 2. pilha de 5 caixas fica estavel
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({20,0.5f,20},{0,-0.5f,0});
    GameObject* b[5];
    for(int i=0;i<5;i++){ b[i]=&s.CreateGameObject("Box"); b[i]->SetBoxCollider({0.5f,0.5f,0.5f}); b[i]->SetBodyType(BodyType::Dynamic); b[i]->GetTransform().SetPosition({0.02f*i, 0.5f + i*1.05f, 0}); }
    Run(s, 5);
    for(int i=0;i<5;i++){ Vector3 p=b[i]->GetTransform().position; std::cout << "2 caixa" << i << " y=" << p.y << " x=" << p.x << "\n"; CHECK(std::fabs(p.y-(0.5f+i)) < 0.03f); CHECK(std::fabs(p.x-0.02f*i) < 0.05f); CHECK(b[i]->GetBody().grounded); }
  }
  { // 3. atrito para uma caixa deslizando; gelo nao para
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({200,0.5f,20},{0,-0.5f,0});
    GameObject& a = s.CreateGameObject("A"); a.SetBoxCollider({0.5f,0.5f,0.5f}); a.SetBodyType(BodyType::Dynamic); a.GetTransform().SetPosition({0,0.5f,0}); a.GetBody().velocity={5,0,0};
    GameObject& c = s.CreateGameObject("C"); c.SetBoxCollider({0.5f,0.5f,0.5f}); c.SetBodyType(BodyType::Dynamic); c.GetTransform().SetPosition({0,0.5f,5}); c.GetBody().velocity={5,0,0}; c.GetBody().friction=0;
    Run(s, 3);
    // mu = sqrt(0.5*0.5)=0.5 -> a = 4.9 m/s2 -> para em v^2/2a = 2.55 m
    std::cout << "3 atrito x=" << a.GetTransform().position.x << " gelo x=" << c.GetTransform().position.x << "\n";
    CHECK(std::fabs(a.GetTransform().position.x - 2.55f) < 0.25f); CHECK(std::fabs(c.GetTransform().position.x - 15.0f) < 0.3f);
  }
  { // 4. parede bloqueia; personagem com pulo so no chao
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({20,0.5f,20},{0,-0.5f,0});
    GameObject& wall = s.CreateGameObject("Wall"); wall.SetBoxCollider({0.2f,2,5}); wall.GetTransform().SetPosition({3,2,0});
    GameObject& p = s.CreateGameObject("Player"); p.SetBoxCollider({0.4f,0.9f,0.4f}); p.SetBodyType(BodyType::Dynamic); p.GetTransform().SetPosition({0,0.9f,0}); p.GetBody().friction = 0; /* personagem: sem atrito para nao "grudar" na parede */
    int jumps=0; bool wantJump=false;
    p.SetUpdateCallback([&](GameObject& self, float){ RigidBody& b=self.GetBody(); b.velocity.x=4; b.velocity.z=0; if(wantJump && b.grounded){ b.velocity.y=6; jumps++; } });
    Run(s, 2);
    std::cout << "4 player x=" << p.GetTransform().position.x << " y=" << p.GetTransform().position.y << "\n";
    CHECK(std::fabs(p.GetTransform().position.x - 2.4f) < 0.02f); CHECK(std::fabs(p.GetTransform().position.y-0.9f)<0.02f);
    wantJump=true; float maxY=0; for(int i=0;i<50;i++){ s.Update(1/60.f); maxY=std::max(maxY,p.GetTransform().position.y);} // 0.83 s: so 1 pulo cabe (voo ~1.22s)
    std::cout << "4 pulos=" << jumps << " altura max=" << maxY-0.9f << "\n";
    CHECK(jumps==1); CHECK(std::fabs((maxY-0.9f) - 1.83f) < 0.12f);
  }
  { // 5. gatilho: enter/exit, nao bloqueia; destruir dentro do callback
    Scene s;
    GameObject& coin = s.CreateGameObject("Coin"); coin.SetSphereCollider(0.5f); coin.SetTrigger(true); coin.GetTransform().SetPosition({3,0,0});
    GameObject& zone = s.CreateGameObject("Zone"); zone.SetBoxCollider({1,1,1}); zone.SetTrigger(true); zone.GetTransform().SetPosition({8,0,0});
    GameObject& p = s.CreateGameObject("P"); p.SetSphereCollider(0.5f); p.SetBodyType(BodyType::Kinematic); p.GetBody().velocity={4,0,0};
    int coinHits=0, zin=0, zout=0;
    coin.SetOnCollisionEnter([&](GameObject& self, GameObject&){ coinHits++; s.DestroyGameObject(&self); });
    zone.SetOnCollisionEnter([&](GameObject&, GameObject& o){ if(&o==&p) zin++; });
    zone.SetOnCollisionExit([&](GameObject&, GameObject& o){ if(&o==&p) zout++; });
    Run(s, 4);
    std::cout << "5 moeda=" << coinHits << " zona in/out=" << zin << "/" << zout << " objetos=" << s.GetGameObjectCount() << " x=" << p.GetTransform().position.x << "\n";
    CHECK(coinHits==1); CHECK(zin==1 && zout==1); CHECK(s.GetGameObjectCount()==2); CHECK(!s.FindGameObject("Coin")); CHECK(std::fabs(p.GetTransform().position.x-16)<0.1f);
  }
  { // 6. raycast e overlap; colisor de objeto girado/escalado/com pai
    Scene s;
    GameObject& box = s.CreateGameObject("Box"); box.SetBoxCollider({1,1,1}); box.GetTransform().SetPosition({0,0,-10});
    GameObject& sph = s.CreateGameObject("Sph"); sph.SetSphereCollider(1); sph.GetTransform().SetPosition({0,0,-5}); sph.GetTransform().SetScale({2,2,2});
    GameObject& trg = s.CreateGameObject("Trg"); trg.SetSphereCollider(1); trg.SetTrigger(true); trg.GetTransform().SetPosition({0,0,-1.5f});
    RaycastHit hit;
    CHECK(s.Raycast({0,0,0},{0,0,-1},100,hit)); CHECK(hit.object==&sph); CHECK(std::fabs(hit.distance-3)<1e-3f); CHECK(std::fabs(hit.normal.z-1)<1e-3f);
    CHECK(s.Raycast({0,0,0},{0,0,-1},100,hit,&sph)); CHECK(hit.object==&box); CHECK(std::fabs(hit.distance-9)<1e-3f); CHECK(std::fabs(hit.normal.z-1)<1e-3f);
    CHECK(!s.Raycast({0,0,0},{0,0,-1},2.5f,hit)); CHECK(!s.Raycast({0,0,0},{0,1,0},100,hit)); CHECK(!s.Raycast({5,0,0},{0,0,-1},100,hit));
    CHECK(s.Raycast({0.5f,10,-10},{0,-1,0},100,hit) && hit.object==&box && std::fabs(hit.point.y-1)<1e-3f && hit.normal.y>0.9f);
    auto near = s.OverlapSphere({0,0,-8.5f},1.0f); CHECK(near.size()==1 && near[0]==&box);
    auto all = s.OverlapSphere({0,0,-5},50); CHECK(all.size()==3);
    box.GetTransform().SetRotation({0,Radians(45),0}); WorldShape ws; ComputeWorldShape(box, ws);
    if (std::string(PhysicsWorld::GetBackendName()) == "Jolt Physics") { CHECK(std::fabs(ws.halfExtents.x-1)<1e-3f && std::fabs(ws.rotation.m[0]-0.70711f)<1e-3f); } // caixa girada de verdade
    else { CHECK(std::fabs(ws.halfExtents.x-1.41421f)<1e-3f && std::fabs(ws.halfExtents.y-1)<1e-3f); }            // caixa que envolve
    GameObject& child = s.CreateGameObject("Child"); child.SetParent(&sph); child.SetBoxCollider({0.5f,0.5f,0.5f}); child.GetTransform().SetPosition({1,0,0});
    ComputeWorldShape(child, ws); CHECK(std::fabs(ws.center.x-2)<1e-4f && std::fabs(ws.center.z+5)<1e-4f && std::fabs(ws.halfExtents.x-1)<1e-4f);
    std::cout << "6 raycast/overlap ok\n";
  }
  { // 7. massas: leve e empurrado pelo pesado; esfera x caixa; cinematico empurra
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({50,0.5f,20},{0,-0.5f,0});
    GameObject& heavy = s.CreateGameObject("H"); heavy.SetBoxCollider({0.5f,0.5f,0.5f}); heavy.SetBodyType(BodyType::Dynamic); heavy.GetBody().mass=10; heavy.GetBody().friction=0; heavy.GetTransform().SetPosition({0,0.5f,0}); heavy.GetBody().velocity={3,0,0};
    GameObject& light = s.CreateGameObject("L"); light.SetSphereCollider(0.5f); light.SetBodyType(BodyType::Dynamic); light.GetBody().mass=1; light.GetBody().friction=0; light.GetTransform().SetPosition({3,0.5f,0});
    GameObject& plat = s.CreateGameObject("K"); plat.SetBoxCollider({0.5f,0.5f,0.5f}); plat.SetBodyType(BodyType::Kinematic); plat.GetTransform().SetPosition({0,0.5f,8}); plat.GetBody().velocity={2,0,0};
    GameObject& crate = s.CreateGameObject("Cr"); crate.SetBoxCollider({0.5f,0.5f,0.5f}); crate.SetBodyType(BodyType::Dynamic); crate.GetTransform().SetPosition({2,0.5f,8});
    Run(s, 2);
    std::cout << "7 pesado v=" << heavy.GetBody().velocity.x << " leve v=" << light.GetBody().velocity.x << " caixote x=" << crate.GetTransform().position.x << " plat x=" << plat.GetTransform().position.x << "\n";
    CHECK(heavy.GetBody().velocity.x > 2.5f); CHECK(light.GetBody().velocity.x >= heavy.GetBody().velocity.x - 0.01f);
    CHECK(light.GetTransform().position.x > heavy.GetTransform().position.x + 0.99f);
    CHECK(std::fabs(plat.GetTransform().position.x-4)<0.05f); CHECK(crate.GetTransform().position.x >= plat.GetTransform().position.x + 0.99f);
  }
  { // 8. criar e destruir objetos dentro do Update; frame longo; bola rapida x parede
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({50,0.5f,50},{0,-0.5f,0});
    GameObject& wall = s.CreateGameObject("Wall"); wall.SetBoxCollider({0.25f,3,10}); wall.GetTransform().SetPosition({10,3,0});
    GameObject& spawner = s.CreateGameObject("Spawner"); int made=0;
    spawner.SetUpdateCallback([&](GameObject& self, float){ if(made<40){ GameObject& b=s.CreateGameObject("Shot"); b.SetSphereCollider(0.2f); b.SetBodyType(BodyType::Dynamic); b.GetTransform().SetPosition({0,1.0f+0.1f*(made%5),-4.0f+0.2f*made}); b.GetBody().velocity={40,0,0}; made++; } else if (made==40) { made++; s.DestroyGameObject(&self);} });
    for(int i=0;i<200;i++) s.Update(i%7==0 ? 0.1f : 1/60.f);
    int through=0, n=0; for(size_t i=0;i<s.GetGameObjectCount();i++){ GameObject* o=s.GetGameObject(i); if(std::string(o->GetName())=="Shot"){ n++; if(o->GetTransform().position.x>10) through++; if(o->GetTransform().position.y < 0.15f) through+=100; } }
    std::cout << "8 tiros=" << n << " atravessaram=" << through << " spawner existe=" << (s.FindGameObject("Spawner")!=nullptr) << "\n";
    CHECK(n==40); CHECK(through==0); CHECK(!s.FindGameObject("Spawner"));
  }
  { // 9. carregadores de modelo (so CPU, sem janela)
    Model robot, crate, house, bad;
    CHECK(GltfLoader::Load("Assets/Models/robot.glb", robot));
    CHECK(robot.parts.size()==8); CHECK(robot.GetTriangleCount()==96);   // pecas que dividem material saem separadas (braco, mao, perna)
    { bool nomes = true; for (const char* n : { "Corpo", "BracoDir", "BracoEsq", "MaoDir", "MaoEsq", "PernaDir", "PernaEsq", "Cabeca (2)" }) { bool achou = false; for (auto& p : robot.parts) achou = achou || p.name == n; nomes = nomes && achou; } CHECK(nomes); }
    CHECK(robot.mergedParts.size()==3 && robot.mergedParts[0].name=="Cabeca" && robot.mergedParts[0].mesh.GetIndices().size()==36*3);   // cabeca + 2 maos, como antes
    bool embedded=false; for(auto& part: robot.parts) if(part.name=="Corpo") embedded = part.textureData && part.textureData->size()>100 && part.texturePath=="Assets/Models/robot.glb#image0";
    CHECK(embedded);
    { // cena antiga apontando para a peca juntada "Bracos" continua abrindo
      struct Disk : AssetProvider { std::map<std::string, Model> m; Texture* LoadTexture(const std::string&) override { return nullptr; }
        const Model* LoadModel(const std::string& p) override { auto it = m.find(p); if (it != m.end()) return &it->second; Model& x = m[p]; return GltfLoader::Load(p, x) ? &x : nullptr; } } disk;
      Scene velha; GameObject& o = velha.CreateGameObject("robo/Bracos"); o.SetMesh(Mesh(), MeshSource::FromModel("Assets/Models/robot.glb", "Bracos", 2));
      Scene nova; CHECK(SceneSerializer::LoadSceneFromString(nova, SceneSerializer::SaveSceneToString(velha), disk));
      const GameObject* b = nova.FindGameObject("robo/Bracos"); CHECK(b && b->HasMesh() && b->GetMesh()->GetIndices().size() == 24u * 3u); }
    Vector3 sz = robot.GetSize(); std::cout << "9 robo tamanho " << sz.x << " x " << sz.y << " x " << sz.z << "\n";
    CHECK(std::fabs(robot.boundsMin.y) < 1e-3f && std::fabs(robot.boundsMax.y-2.15f) < 1e-3f);
    // todas as normais unitarias e apontando para fora do proprio triangulo (testa o espelhamento)
    int badNormals=0; for(auto& part: robot.parts){ auto& v=part.mesh.GetVertices(); auto& ix=part.mesh.GetIndices(); for(size_t t=0;t+2<ix.size();t+=3){ Vector3 fn=(v[ix[t+1]].position-v[ix[t]].position).Cross(v[ix[t+2]].position-v[ix[t]].position).Normalized(); for(int k=0;k<3;k++){ const Vector3& n=v[ix[t+k]].normal; if(std::fabs(n.Length()-1)>1e-3f || n.Dot(fn)<0.5f) badNormals++; } } }
    CHECK(badNormals==0);
    CHECK(GltfLoader::Load("Assets/Models/crate.gltf", crate)); CHECK(crate.parts.size()==1 && crate.parts[0].texturePath=="Assets/Textures/checker.png" && !crate.parts[0].textureData);
    CHECK(crate.parts[0].mesh.GetVertices()[0].texCoordV == 0.0f); // v invertido: 1 - 1
    bool tinted=false; for(auto& v: crate.parts[0].mesh.GetVertices()) if(v.position.y<0 && std::fabs(v.color.y-170/255.f)<1e-3f) tinted=true; CHECK(tinted);
    CHECK(ObjLoader::Load("Assets/Models/house.obj", house)); CHECK(house.parts.size()==3 && house.GetTriangleCount()==38);
    std::cout << "(as 2 mensagens de erro abaixo sao esperadas)\n";
    CHECK(!GltfLoader::Load("Assets/Models/naoexiste.glb", bad)); CHECK(!GltfLoader::Load("Assets/Models/house.obj", bad));
  }
  { // 10. texto UTF-8 e caminhos
    std::string t = "a\xC3\xA7\xE2\x82\xAC\xFFz\xC3"; size_t i=0;
    CHECK(Font::NextCodepoint(t,i)=='a'); CHECK(Font::NextCodepoint(t,i)==0xE7); CHECK(Font::NextCodepoint(t,i)==0x20AC);
    CHECK(Font::NextCodepoint(t,i)=='?'); CHECK(Font::NextCodepoint(t,i)=='z'); CHECK(Font::NextCodepoint(t,i)=='?'); CHECK(i==t.size());
    CHECK(FileSystem::NormalizePath("Assets/Models/../Textures\\a.png")=="Assets/Textures/a.png");
    CHECK(FileSystem::NormalizePath("../x/./y")=="../x/y"); CHECK(FileSystem::NormalizePath("/abs/b/../c")=="/abs/c");
    std::cout << "10 utf-8/caminhos ok\n";
  }
  { // 11. audio (funciona tambem sem placa de som, em modo silencioso)
    AudioSystem audio;
    if (audio.Initialize()) {
      CHECK(audio.Play("Assets/Sounds/coin.wav")); CHECK(audio.PlayAt("Assets/Sounds/bounce.wav", {3,0,0}, 0.5f, 1.5f));
      CHECK(audio.GetActiveSoundCount()==2);
      std::cout << "(a mensagem de erro abaixo e esperada)\n";
      CHECK(!audio.Play("Assets/Sounds/naoexiste.wav")); CHECK(!audio.Play("Assets/Sounds/naoexiste.wav"));
      for (int k=0;k<70;k++) CHECK(audio.Play("Assets/Sounds/throw.wav") == (k < 46)); // limite de 48 sons
      CHECK(audio.PlayMusic("Assets/Sounds/music.wav", 0.3f)); CHECK(audio.IsMusicPlaying());
      audio.SetMusicPaused(true); CHECK(!audio.IsMusicPlaying()); audio.SetMusicPaused(false); CHECK(audio.IsMusicPlaying());
      int waited=0; while (audio.GetActiveSoundCount()>0 && waited<3000) { SDL_Delay(50); waited+=50; audio.Update(); }
      std::cout << "11 audio: sons terminaram em ~" << waited << " ms, saida real=" << audio.HasOutputDevice() << "\n";
      CHECK(audio.GetActiveSoundCount()==0); CHECK(waited>=300 && waited<1500); CHECK(audio.IsMusicPlaying());
      if (AudioSystem::SupportsOgg()) { // OGG (stb_vorbis): efeito e musica
        CHECK(audio.Play("Assets/Sounds/music.ogg", 0.0f)); CHECK(audio.GetActiveSoundCount()==1);
        CHECK(audio.PlayMusic("Assets/Sounds/music.ogg", 0.3f)); CHECK(audio.IsMusicPlaying());
        std::cout << "11 audio: OGG ok\n";
      } else std::cout << "11 audio: OGG desligado neste build (sem External/stb/stb_vorbis.c)\n";
      audio.Shutdown(); CHECK(!audio.Play("Assets/Sounds/coin.wav"));
    } else std::cout << "11 audio indisponivel neste computador (teste pulado)\n";
  }
  if (std::string(PhysicsWorld::GetBackendName()) == "Jolt Physics")
  { // 12. so com a Jolt: rotacao, rampa, objetos tombando
    Scene s;
    GameObject& floor = s.CreateGameObject("Floor"); floor.SetBoxCollider({30,0.5f,30},{0,-0.5f,0});
    // rampa: caixa parada girada 25 graus
    GameObject& ramp = s.CreateGameObject("Ramp"); ramp.SetBoxCollider({4,0.25f,2}); ramp.GetTransform().SetPosition({0,2.5f,0}); ramp.GetTransform().SetRotation({0,0,Radians(25)});
    GameObject& ball = s.CreateGameObject("Ball"); ball.SetSphereCollider(0.4f); ball.SetBodyType(BodyType::Dynamic); ball.GetTransform().SetPosition({2.5f,5.0f,0}); ball.GetBody().friction = 1.0f;
    // caixa inclinada 30 graus: deve tombar e deitar
    GameObject& tip = s.CreateGameObject("Tip"); tip.SetBoxCollider({0.5f,0.5f,0.5f}); tip.SetBodyType(BodyType::Dynamic); tip.GetTransform().SetPosition({10,1.5f,10}); tip.GetTransform().SetRotation({0,0,Radians(30)});
    // igual, mas com a rotacao travada: fica inclinada, apoiada na quina
    GameObject& frozen = s.CreateGameObject("Frozen"); frozen.SetBoxCollider({0.5f,0.5f,0.5f}); frozen.SetBodyType(BodyType::Dynamic); frozen.GetTransform().SetPosition({-10,1.5f,10}); frozen.GetTransform().SetRotation({0,0,Radians(30)}); frozen.GetBody().freezeRotation = true;
    // sem gravidade, girada nos 3 eixos: a conversao de rotacao tem de preservar a orientacao
    GameObject& spin = s.CreateGameObject("Spin"); spin.SetBoxCollider({0.5f,0.5f,0.5f}); spin.SetBodyType(BodyType::Dynamic); spin.GetBody().gravityScale = 0; spin.GetTransform().SetPosition({0,20,-10}); spin.GetTransform().SetRotation({0.3f,1.2f,-0.7f});
    const Matrix4 before = spin.GetTransform().GetMatrix();
    float maxSpin = 0; for (int i=0;i<240;i++){ s.Update(1/60.f); maxSpin = std::max(maxSpin, ball.GetBody().angularVelocity.Length()); }
    const Matrix4 after = spin.GetTransform().GetMatrix(); float diff=0; for(int i=0;i<16;i++) diff=std::max(diff,std::fabs(before.m[i]-after.m[i]));
    Vector3 bp = ball.GetTransform().position; float tz = Degrees(tip.GetTransform().rotation.z), fz = Degrees(frozen.GetTransform().rotation.z);
    std::cout << "12 bola na rampa x=" << bp.x << " y=" << bp.y << " giro max=" << maxSpin << " | caixa tombou para " << tz << " graus, y=" << tip.GetTransform().position.y << " | travada " << fz << " graus, y=" << frozen.GetTransform().position.y << " | erro de rotacao=" << diff << "\n";
    CHECK(bp.x < -3.0f); CHECK(std::fabs(bp.y-0.4f) < 0.05f); CHECK(maxSpin > 3.0f);                    // rolou rampa abaixo
    float mod = std::fabs(std::fmod(std::fabs(tz), 90.0f)); CHECK(mod < 2.0f || mod > 88.0f); CHECK(std::fabs(tip.GetTransform().position.y-0.5f) < 0.03f);
    CHECK(std::fabs(fz-30.0f) < 1e-3f); CHECK(frozen.GetTransform().position.y > 0.62f);
    CHECK(diff < 1e-4f);
    RaycastHit hit; CHECK(s.Raycast({0,10,0},{0,-1,0},50,hit) && hit.object==&ramp && std::fabs(hit.normal.y-std::cos(Radians(25)))<0.01f && std::fabs(hit.normal.x+std::sin(Radians(25)))<0.01f);
  }
  { // 13. controle (gamepad), usando um controle virtual do SDL
    if (SDL_Init(SDL_INIT_GAMEPAD)) {
      Input input; SDL_Event e;
      auto pump = [&]{ input.BeginFrame(); SDL_Delay(5); while (SDL_PollEvent(&e)) input.ProcessEvent(e); };
      SDL_VirtualJoystickDesc desc; SDL_INIT_INTERFACE(&desc);
      desc.type = SDL_JOYSTICK_TYPE_GAMEPAD; desc.naxes = SDL_GAMEPAD_AXIS_COUNT; desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
      SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc); SDL_Joystick* joy = id ? SDL_OpenJoystick(id) : nullptr;
      if (joy) {
        pump(); pump(); CHECK(input.IsGamepadConnected());
        std::cout << "13 controle virtual: '" << input.GetGamepadName() << "'\n";
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, true);
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, 32767); SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTY, -32768);
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHTX, 3000);   // dentro da zona morta
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
        pump();
        CHECK(input.WasGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH)); CHECK(input.IsGamepadButtonDown(SDL_GAMEPAD_BUTTON_SOUTH)); CHECK(!input.IsGamepadButtonDown(SDL_GAMEPAD_BUTTON_EAST));
        CHECK(std::fabs(input.GetGamepadLeftX()-1) < 1e-3f); CHECK(std::fabs(input.GetGamepadLeftY()-1) < 1e-3f); // cima = +1
        CHECK(input.GetGamepadRightX()==0.0f); CHECK(std::fabs(input.GetGamepadRightTrigger()-1) < 1e-3f); CHECK(input.GetGamepadLeftTrigger()==0.0f);
        pump(); CHECK(!input.WasGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH)); CHECK(input.IsGamepadButtonDown(SDL_GAMEPAD_BUTTON_SOUTH)); // "pressed" so 1 frame
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, false); SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, 16384);
        pump(); CHECK(input.WasGamepadButtonReleased(SDL_GAMEPAD_BUTTON_SOUTH)); CHECK(!input.IsGamepadButtonDown(SDL_GAMEPAD_BUTTON_SOUTH));
        CHECK(std::fabs(input.GetGamepadLeftX()-0.412f) < 0.01f); // (0.5 - 0.15) / 0.85
        input.RumbleGamepad(0.5f, 0.5f, 50); // nao deve dar erro mesmo sem motor
        SDL_CloseJoystick(joy); SDL_DetachVirtualJoystick(id); pump(); pump();
        CHECK(!input.IsGamepadConnected()); CHECK(input.GetGamepadLeftX()==0.0f);
      } else std::cout << "13 controle virtual indisponivel (teste pulado)\n";
      input.Shutdown(); SDL_Quit();
    } else std::cout << "13 SDL gamepad indisponivel (teste pulado)\n";
  }
  { // 14. configuracoes em JSON
    const std::string path = "vertex_test_settings.json";
    Settings a; a.windowWidth = 1600; a.windowHeight = 900; a.vsync = false; a.masterVolume = 0.35f; a.musicOn = false; a.showColliders = true;
    CHECK(a.Save(path)); Settings b; CHECK(b.Load(path));
    CHECK(b.windowWidth==1600 && b.windowHeight==900 && !b.vsync && std::fabs(b.masterVolume-0.35f)<1e-6f && !b.musicOn && b.showColliders && b.showHud);
    std::cout << "(a mensagem de erro abaixo e esperada)\n";
    { std::ofstream f(path); f << "{ isto nao e json"; } Settings c; CHECK(!c.Load(path)); CHECK(c.windowWidth==1280);
    { std::ofstream f(path); f << R"({"window":{"width":"texto","height":99999,"vsync":1},"audio":[1,2],"outro":true})"; }
    Settings d; CHECK(d.Load(path)); CHECK(d.windowWidth==1280 && d.windowHeight==16384 && d.vsync && d.masterVolume==1.0f); // tipos errados ignorados, absurdos limitados
    Settings e2; CHECK(!e2.Load("arquivo_que_nao_existe.json")); std::remove(path.c_str());
    std::cout << "14 configuracoes JSON ok\n";
  }
  { // 15. ECS (EnTT) dentro da cena
    struct Vida { int pontos; }; struct Veneno { int dano; };
    Scene s; entt::registry& reg = s.GetRegistry();
    for (int i=0;i<10;i++){ auto en = reg.create(); reg.emplace<Vida>(en, 100); if (i%2==0) reg.emplace<Veneno>(en, 7+i); }
    int n=0; for (auto [en, vida, veneno] : reg.view<Vida, Veneno>().each()) { vida.pontos -= veneno.dano; n++; }
    int total=0; for (auto [en, vida] : reg.view<Vida>().each()) total += vida.pontos;
    CHECK(n==5); CHECK(total == 1000 - (7+9+11+13+15));
    s.Clear(); CHECK(reg.view<Vida>().size()==0);
    std::cout << "15 EnTT ok\n";
  }
  { // 16. cenas e prefabs em arquivo
    // Carregador sem GPU: modelos de verdade, texturas nao (sem OpenGL aqui).
    struct TestAssets : AssetProvider {
      std::map<std::string, std::unique_ptr<Model>> models; int textureRequests = 0;
      Texture* LoadTexture(const std::string&) override { textureRequests++; return nullptr; }
      const Model* LoadModel(const std::string& path) override {
        auto it = models.find(path); if (it != models.end()) return it->second.get();
        auto m = std::make_unique<Model>();
        const bool ok = (path.size() > 4 && (path.substr(path.size()-4) == ".glb" || path.substr(path.size()-5) == ".gltf")) ? GltfLoader::Load(path, *m) : ObjLoader::Load(path, *m);
        if (!ok) return nullptr; return (models[path] = std::move(m)).get(); }
    } assets;
    int applied = 0;
    auto registerAll = [&](Scene& sc){ sc.RegisterBehavior("Contar", [&](GameObject& o){ applied++; o.SetProperty("vivo", true); }); };

    Scene a; registerAll(a);
    a.SetBackgroundColor({0.1f,0.2f,0.3f}); a.SetAmbientColor({0.4f,0.5f,0.6f}); a.SetShadowArea({1,2,3}, 20); a.GetPhysics().SetGravity({0,-5,0});
    a.GetCamera().SetPosition({1,2,3}); a.GetCamera().SetRotation({Radians(-10), Radians(30), 0}); a.GetCamera().SetFOV(75);
    a.GetDirectionalLight().SetDirection({0,-1,0}); a.GetDirectionalLight().SetIntensity(3.5f);
    GameObject& floor = a.CreateGameObject("Chão com acento"); floor.SetPrimitive(MeshSource::Plane(20, 4)); floor.SetBoxCollider({10,0.5f,10},{0,-0.5f,0});
    GameObject& ball = a.CreateGameObject("Bola"); ball.SetPrimitive(MeshSource::Sphere(24, 12)); ball.GetTransform().SetPosition({1.5f,3,-2}); ball.GetTransform().SetRotation({Radians(15),Radians(-45),Radians(90)}); ball.GetTransform().SetScale({0.5f,0.5f,0.5f});
    ball.SetSphereCollider(1); ball.SetBodyType(BodyType::Dynamic); ball.GetBody().mass = 3; ball.GetBody().restitution = 0.7f; ball.GetBody().freezeRotation = true; ball.GetBody().velocity = {1,2,3};
    ball.GetMaterial().SetBaseColor({0.9f,0.1f,0.2f}); ball.GetMaterial().SetMetallic(1); ball.GetMaterial().SetTextureSource("Assets/Textures/checker.png");
    ball.SetProperty("vel", 4.5f); ball.SetProperty("nome", std::string("Zé \"bola\"")); ball.SetProperty("ligado", true); ball.SetProperty("alvo", Vector3(1,2,3));
    a.AddBehavior(ball, "Contar"); a.AddBehavior(ball, "NaoExiste");
    GameObject& trigger = a.CreateGameObject("Gatilho"); trigger.SetPrimitive(MeshSource::Cube()); trigger.SetBoxCollider({1,1,1}); trigger.SetTrigger(true); trigger.SetActive(false); trigger.SetCastShadows(false); trigger.SetRotationSpeed({0, Radians(90), 0});
    GameObject& house = a.CreateGameObject("Casa"); house.GetTransform().SetPosition({5,0,0});
    { const Model* m = assets.LoadModel("Assets/Models/house.obj"); CHECK(m && m->parts.size()==3);
      for (size_t i=0;i<m->parts.size();i++){ GameObject& part = a.CreateGameObject(("Casa/"+m->parts[i].name).c_str()); part.SetParent(&house); part.SetMesh(m->parts[i].mesh, MeshSource::FromModel("Assets/Models/house.obj", m->parts[i].name, (int)i)); } }
    GameObject& custom = a.CreateGameObject("Custom"); custom.SetMesh(Mesh::CreateCube()); // nao salvavel: avisa
    std::cout << "(1 aviso de malha Custom e 1 de comportamento nao registrado sao esperados)\n";

    { // malha Custom: avisa, e o objeto volta sem malha
      Scene x; GameObject* c = SceneSerializer::LoadSceneFromString(x, SceneSerializer::SaveSceneToString(a), assets, "custom") ? x.FindGameObject("Custom") : nullptr;
      CHECK(c && !c->HasMesh()); }
    a.DestroyGameObject(&custom);
    const std::string text1 = SceneSerializer::SaveSceneToString(a);
    applied = 0; Scene b; registerAll(b);
    CHECK(SceneSerializer::LoadSceneFromString(b, text1, assets, "teste"));
    CHECK(b.GetGameObjectCount() == a.GetGameObjectCount());
    CHECK(applied == 1);
    GameObject* b2 = b.FindGameObject("Bola");
    CHECK(b2 && b2->HasMesh() && b2->GetMeshSource().kind==MeshSource::Kind::Sphere && b2->GetMeshSource().segments==24);
    if (b2) {
      const Vector3 r = b2->GetTransform().rotation; CHECK(std::fabs(r.x-Radians(15))<1e-4f && std::fabs(r.y-Radians(-45))<1e-4f && std::fabs(r.z-Radians(90))<1e-4f);
      CHECK(b2->GetBody().type==BodyType::Dynamic && b2->GetBody().mass==3 && b2->GetBody().freezeRotation && b2->GetBody().velocity==Vector3(1,2,3));
      CHECK(b2->GetMaterial().GetTextureSource()=="Assets/Textures/checker.png" && b2->GetMaterial().GetMetallic()==1);
      CHECK(b2->GetFloat("vel")==4.5f && b2->GetString("nome")=="Zé \"bola\"" && b2->GetBool("ligado") && b2->GetVector3("alvo")==Vector3(1,2,3) && b2->GetBool("vivo"));
      CHECK(b2->HasBehavior("Contar") && b2->HasBehavior("NaoExiste")); }
    GameObject* t2 = b.FindGameObject("Gatilho"); CHECK(t2 && !t2->IsActive() && !t2->GetCastShadows() && t2->GetCollider().isTrigger && std::fabs(t2->GetRotationSpeed().y-Radians(90))<1e-4f);
    GameObject* roof = b.FindGameObject("Casa/Roof"); GameObject* house2 = b.FindGameObject("Casa");
    CHECK(roof && house2 && roof->GetParent()==house2 && roof->HasMesh() && roof->GetMeshSource().partName=="Roof");
    CHECK(b.GetShadowRadius()==20 && b.GetPhysics().GetGravity()==Vector3(0,-5,0) && std::fabs(b.GetCamera().GetFOV()-75)<1e-4f);
    // salvar o que foi carregado da exatamente o MESMO texto
    std::string text2 = SceneSerializer::SaveSceneToString(b);
    CHECK(text1 == text2);

    // arquivos de verdade + gravacao segura
    const std::string path = "teste_cena.vscene";
    CHECK(SceneSerializer::SaveScene(b, path)); CHECK(FileSystem::Exists(path) && !FileSystem::Exists(path + ".tmp"));
    Scene c; registerAll(c); CHECK(SceneSerializer::LoadScene(c, path, assets)); CHECK(c.GetGameObjectCount()==b.GetGameObjectCount()); std::remove(path.c_str());

    // as cenas da demo abrem, e abrir -> salvar -> abrir -> salvar e estavel
    for (const char* file : {"Assets/Scenes/demo.vscene", "Assets/Scenes/arena.vscene"}) {
      Scene d; registerAll(d); for (const char* n : {"ImpactSound","Orbiter","TriggerFeedback"}) d.RegisterBehavior(n, [](GameObject&){});
      const int before = assets.textureRequests;
      CHECK(SceneSerializer::LoadScene(d, file, assets));
      const std::string once = SceneSerializer::SaveSceneToString(d);
      Scene e; for (const char* n : {"ImpactSound","Orbiter","TriggerFeedback"}) e.RegisterBehavior(n, [](GameObject&){});
      CHECK(SceneSerializer::LoadSceneFromString(e, once, assets, file)); CHECK(SceneSerializer::SaveSceneToString(e) == once);
      int meshes = 0; for (size_t i=0;i<d.GetGameObjectCount();i++) if (d.GetGameObject(i)->HasMesh()) meshes++;
      std::cout << "16 " << file << ": " << d.GetGameObjectCount() << " objetos, " << meshes << " com malha, " << (assets.textureRequests-before) << " texturas pedidas\n";
      CHECK(d.GetGameObjectCount() >= 19); }

    // arquivos com problema: nada quebra e a cena atual fica intacta
    std::cout << "(as mensagens de erro/aviso abaixo sao esperadas)\n";
    const size_t count = b.GetGameObjectCount();
    CHECK(!SceneSerializer::LoadSceneFromString(b, "{ isto nao e json", assets, "lixo"));
    CHECK(!SceneSerializer::LoadSceneFromString(b, "[1,2,3]", assets, "lista"));
    CHECK(!SceneSerializer::LoadSceneFromString(b, R"({"format":"vertex-prefab","objects":[]})", assets, "prefab-como-cena"));
    CHECK(!SceneSerializer::LoadSceneFromString(b, R"({"objects":5})", assets, "objects-errado"));
    CHECK(b.GetGameObjectCount() == count);
    CHECK(!SceneSerializer::LoadScene(b, "nao_existe.vscene", assets)); CHECK(b.GetGameObjectCount() == count);
    Scene w;
    CHECK(SceneSerializer::LoadSceneFromString(w, R"({"version":99,"camera":{"position":"aqui","near":5,"far":1},"objects":[
      {"id":1,"name":"A","parent":2,"mesh":{"primitive":"cubo"}},
      {"id":2,"name":"B","parent":1,"transform":{"scale":[2,2]},"mesh":{"model":"Assets/Models/sumiu.obj","part":"X"}},
      {"id":2,"name":"C","parent":77,"mesh":{"primitive":"sphere","segments":99999},"collider":{"shape":"capsula"},"body":{"type":"voando","mass":-5}},
      7, {"name":42,"properties":{"lista":[1,"a"]},"behaviors":"nao-e-lista"}]})", assets, "torto"));
    CHECK(w.GetGameObjectCount()==4);
    GameObject* A = w.FindGameObject("A"); GameObject* B = w.FindGameObject("B"); GameObject* C = w.FindGameObject("C");
    CHECK(A && B && C && !(A->GetParent()==B && B->GetParent()==A)); // ciclo quebrado
    CHECK(B && B->GetTransform().scale==Vector3(1,1,1) && !B->HasMesh() && B->GetMeshSource().modelPath=="Assets/Models/sumiu.obj");
    CHECK(C && !C->GetParent() && C->GetMeshSource().segments==512 && C->GetBody().mass>0);
    CHECK(w.GetCamera().GetNearPlane() < w.GetCamera().GetFarPlane());

    // prefab: objeto + filhos, duas copias
    const std::string prefab = SceneSerializer::SavePrefabToString(b, *house2);
    Scene p; GameObject* p1 = SceneSerializer::InstantiatePrefabFromString(p, prefab, assets, "casa");
    GameObject* p2 = SceneSerializer::InstantiatePrefabFromString(p, prefab, assets, "casa");
    CHECK(p1 && p2 && p1 != p2 && p.GetGameObjectCount()==8 && std::string(p1->GetName())=="Casa" && !p1->GetParent());
    int kids = 0; for (size_t i=0;i<p.GetGameObjectCount();i++) if (p.GetGameObject(i)->GetParent()==p2) kids++; CHECK(kids==3);
    CHECK(!SceneSerializer::InstantiatePrefabFromString(p, text1, assets, "cena-como-prefab"));
    GameObject* crate = SceneSerializer::InstantiatePrefab(p, "Assets/Prefabs/crate.vprefab", assets);
    CHECK(crate && crate->GetBody().type==BodyType::Dynamic && crate->HasBehavior("ImpactSound"));

    // fisica: trocar de cena com corpos ativos nao deixa restos
    Scene f; GameObject& fl = f.CreateGameObject("F"); fl.SetBoxCollider({5,0.5f,5}); GameObject& bx = f.CreateGameObject("X"); bx.SetBoxCollider({0.5f,0.5f,0.5f}); bx.SetBodyType(BodyType::Dynamic); bx.GetTransform().SetPosition({0,3,0});
    for (int i=0;i<30;i++) f.Update(1/60.f);
    CHECK(SceneSerializer::LoadSceneFromString(f, R"({"objects":[{"name":"So","collider":{"shape":"box","halfExtents":[1,1,1]},"transform":{"position":[0,-10,0]}}]})", assets, "troca"));
    for (int i=0;i<30;i++) f.Update(1/60.f);
    RaycastHit hit; CHECK(!f.Raycast({0,10,0},{0,-1,0},15,hit)); CHECK(f.Raycast({0,10,0},{0,-1,0},50,hit) && std::string(hit.object->GetName())=="So");
    std::cout << "16 cenas e prefabs ok\n";
  }
  { // 17. gizmo: matriz do mundo -> posicao/rotacao/escala (com e sem pai)
    Scene g; GameObject& pai = g.CreateGameObject("Pai"); GameObject& filho = g.CreateGameObject("Filho"); filho.SetParent(&pai);
    pai.GetTransform().SetPosition({3,1,-2}); pai.GetTransform().SetRotation({0.4f,-1.1f,0.25f}); pai.GetTransform().SetScale({2,2,2});
    float worst = 0;
    const Vector3 rots[] = {{0,0,0},{0.3f,1.2f,-0.7f},{-1.2f,2.8f,0.5f},{1.5f,0.2f,-2.9f},{0.0f,-3.0f,1.0f}};
    for (const Vector3& rot : rots) for (int withParent = 0; withParent < 2; ++withParent) {
      GameObject& o = withParent ? filho : pai;
      Transform saved = o.GetTransform();
      o.GetTransform().SetPosition({1.5f,-0.5f,4}); o.GetTransform().SetRotation(rot); o.GetTransform().SetScale({0.5f,1.5f,2.5f});
      const Matrix4 world = o.GetWorldMatrix();
      o.GetTransform().SetPosition({0,0,0}); o.GetTransform().SetRotation({0,0,0}); o.GetTransform().SetScale({1,1,1});
      TransformGizmo::ApplyWorldMatrix(o, world);
      const Matrix4 back = o.GetWorldMatrix(); for (int i=0;i<16;i++) worst = std::max(worst, std::fabs(back.m[i]-world.m[i]));
      CHECK(std::fabs(o.GetTransform().scale.y-1.5f) < 1e-3f);
      if (withParent) o.GetTransform() = saved; }
    Matrix4 inv; CHECK(TransformGizmo::Inverse(pai.GetWorldMatrix(), inv)); const Matrix4 id = pai.GetWorldMatrix() * inv;
    for (int i=0;i<16;i++) worst = std::max(worst, std::fabs(id.m[i] - (i%5==0 ? 1.0f : 0.0f)));
    std::cout << "17 gizmo: maior erro na ida e volta da matriz = " << worst << "\n";
    CHECK(worst < 1e-4f);
  }
  { // 18. editor: desfazer, projetos, clique na cena
    using namespace VertexEditor;
    const int before = fails;
    // desfazer/refazer por fotografias
    UndoStack u(3);
    CHECK(!u.CanUndo());
    u.Push({"A", 0, "um"}); u.Push({"B", 1, "dois"});
    CHECK(u.GetUndoLabel() == "dois");
    UndoStack::State s1 = u.Undo({"C", 2, ""});
    CHECK(s1.scene == "B" && s1.selection == 1 && u.CanRedo() && u.GetRedoLabel() == "dois");
    UndoStack::State s2 = u.Redo(s1);
    CHECK(s2.scene == "C" && s2.selection == 2 && u.GetUndoLabel() == "dois");
    u.Push({"D", 0, "tres"}); CHECK(!u.CanRedo());
    u.Push({"E", 0, "quatro"}); u.Push({"F", 0, "cinco"});
    CHECK(u.GetUndoCount() == 3); // limite
    // projeto: criar, abrir, caminhos relativos
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / "vertex_teste_projeto";
    fs::remove_all(tmp);
    EditorProject p; std::string err;
    CHECK(!EditorProject::Create(tmp.string(), "nome/ruim", p, err));
    CHECK(EditorProject::Create(tmp.string(), "MeuJogo", p, err));
    CHECK(fs::exists(fs::path(p.root) / "Projeto.vproject") && fs::exists(fs::path(p.root) / "Assets/Models") && fs::exists(fs::path(p.root) / "Scenes/main.vscene"));
    CHECK(!EditorProject::Create(tmp.string(), "MeuJogo", p, err)); // ja existe
    EditorProject q;
    CHECK(EditorProject::Open(p.root, q, err) && q.name == "MeuJogo" && q.startScene == "Scenes/main.vscene");
    CHECK(q.ToRelative(q.root + "/Assets/a.png") == "Assets/a.png");
    CHECK(q.ToAbsolute("Scenes/x.vscene") == q.root + "/Scenes/x.vscene");
    { Scene cena; struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      CHECK(SceneSerializer::LoadScene(cena, q.ToAbsolute(q.startScene), na) && cena.GetGameObjectCount() == 2 && cena.FindGameObject("Cubo")); }
    // pasta comum vira projeto
    fs::create_directories(tmp / "Solta");
    EditorProject r; CHECK(EditorProject::Open((tmp / "Solta").string(), r, err) && fs::exists(tmp / "Solta/Projeto.vproject"));
    EditorSettings st; st.AddRecent("a"); st.AddRecent("b"); st.AddRecent("a");
    CHECK(st.recentProjects.size() == 2 && st.recentProjects[0] == "a");
    CHECK(st.Save((tmp / "editor.json").string())); EditorSettings st2; CHECK(st2.Load((tmp / "editor.json").string()) && st2.recentProjects == st.recentProjects);
    fs::remove_all(tmp);
    // clique: raio contra triangulos (sem fisica, sem GPU)
    Scene c;
    GameObject& chao = c.CreateGameObject("Chao"); chao.SetPrimitive(MeshSource::Plane(10.0f));
    GameObject& caixa = c.CreateGameObject("Caixa"); caixa.SetPrimitive(MeshSource::Cube()); caixa.GetTransform().SetPosition({0,1,0});
    GameObject& parte = c.CreateGameObject("Parte"); parte.SetPrimitive(MeshSource::Cube()); parte.SetParent(&caixa); parte.GetTransform().SetPosition({3,0,0});
    EditorPicking::Hit hit;
    { const bool h = EditorPicking::Pick(c, {0,5,0}, {0,-1,0}, hit); std::cout << "18 distancia ate o topo da caixa: " << hit.distance << "\n";
      CHECK(h && hit.object == &caixa && std::fabs(hit.distance - 3.0f) < 1e-3f); } // cubo vai de -1 a 1
    CHECK(EditorPicking::Pick(c, {-3,5,0}, {0,-1,0}, hit) && hit.object == &chao && std::fabs(hit.point.y) < 1e-4f);
    CHECK(EditorPicking::Pick(c, {3,5,0}, {0,-1,0}, hit) && hit.object == &parte);
    CHECK(!EditorPicking::Pick(c, {0,5,0}, {0,1,0}, hit));
    caixa.SetActive(false); CHECK(EditorPicking::Pick(c, {0,5,0}, {0,-1,0}, hit) && hit.object == &chao); caixa.SetActive(true);
    // selecao estilo Unity: 1o clique pega o topo, o 2o desce
    CHECK(EditorPicking::ChooseSelection(parte, nullptr) == &caixa);
    CHECK(EditorPicking::ChooseSelection(parte, &caixa) == &parte);
    CHECK(EditorPicking::ChooseSelection(parte, &parte) == &parte);
    Vector3 mn, mx; CHECK(EditorPicking::WorldBounds(c, caixa, mn, mx) && std::fabs(mx.x - 4.0f) < 1e-4f && std::fabs(mn.x + 1.0f) < 1e-4f);
    CHECK(EditorPicking::CollectWithChildren(c, caixa).size() == 2);
    Vector3 pt; CHECK(EditorPicking::RayPlaneY({0,4,4}, Vector3(0,-1,-1).Normalized(), 0.0f, pt) && std::fabs(pt.z) < 1e-4f);
    // console: o que e aviso e o que e erro
    CHECK(EditorConsole::Classify("Aviso: textura nao encontrada", true) == EditorConsole::Level::Warning);
    CHECK(EditorConsole::Classify("Erro ao abrir", true) == EditorConsole::Level::Error);
    CHECK(EditorConsole::Classify("Cena aberta", false) == EditorConsole::Level::Info);
    std::cout << "18 editor: desfazer, projetos e clique " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 19. scripts Lua: Start/Update, props do inspetor, colisao, erros com linha, recarga, input
    namespace fs = std::filesystem;
    const int before = fails;
    const fs::path dir = fs::temp_directory_path() / "vertex_teste_scripts";
    fs::remove_all(dir); fs::create_directories(dir);
    auto write = [](const fs::path& p, const std::string& text) { std::ofstream f(p, std::ios::binary); f << text; };
    const std::string sobe = (dir / "Sobe.lua").string();
    write(sobe,
      "local Sobe = { props = { velocidade = 2.0, nome = 'x', ligado = true, alvo = Vec3(1,2,3) } }\n"
      "function Sobe:Start() self.object:Set('comecou', true) end\n"
      "function Sobe:Update(dt) self.object.position = self.object.position + Vec3(0, self.velocidade * dt, 0) end\n"
      "function Sobe:OnCollisionEnter(outro) self.object:Set('bateu', outro.name) end\n"
      "return Sobe\n");
    const std::string quebrado = (dir / "Quebrado.lua").string();
    write(quebrado,
      "local Q = {}\n"
      "function Q:Update(dt)\n"
      "  local nada = nil\n"
      "  nada.campo = 1\n"   // linha 4
      "end\n"
      "return Q\n");
    const std::string sintaxe = (dir / "Sintaxe.lua").string();
    write(sintaxe, "local S = {\nfunction\nreturn S\n");

    Scene sc;
    Input input;
    std::vector<std::string> errors;
    ScriptServices services;
    services.input = &input;
    services.onError = [&errors](const std::string& m) { errors.push_back(m); };
    ScriptSystem scripts;
    CHECK(scripts.Initialize(sc, services));

    std::vector<ScriptProperty> props; std::string err;
    CHECK(scripts.GetScriptProperties(sobe, props, err) && props.size() == 4 && props[0].name == "alvo" &&
          std::get<Vector3>(props[0].value).y == 2.0f && std::get<float>(props[3].value) == 2.0f);
    CHECK(!scripts.GetScriptProperties(sintaxe, props, err) && err.find("Sintaxe.lua:") != std::string::npos);

    GameObject& a = sc.CreateGameObject("A"); a.SetScript(sobe);
    GameObject& b = sc.CreateGameObject("B"); b.SetScript(sobe); b.SetProperty("velocidade", 10.0f); // valor do inspetor
    GameObject& q = sc.CreateGameObject("Q"); q.SetScript(quebrado);
    scripts.Start();
    CHECK(a.GetBool("comecou", false) && scripts.HasRunningScripts());
    for (int i = 0; i < 10; ++i) { scripts.Update(0.1f); }
    CHECK(std::fabs(a.GetTransform().position.y - 2.0f) < 1e-3f);
    CHECK(std::fabs(b.GetTransform().position.y - 10.0f) < 1e-3f);
    // erro de execucao: arquivo e linha, uma vez so, e o resto continua
    CHECK(errors.size() == 1 && errors[0].find("Quebrado.lua:4:") != std::string::npos);
    std::cout << "19 mensagem de erro: " << (errors.empty() ? "" : errors[0]) << "\n";
    // mudar a propriedade durante o jogo (inspetor) chega ao script
    a.SetProperty("velocidade", 0.0f);
    const float y = a.GetTransform().position.y; scripts.Update(0.5f);
    CHECK(std::fabs(a.GetTransform().position.y - y) < 1e-5f);
    // Lua chamando a engine
    CHECK(scripts.RunString(
      "local o = Scene.Find('A'); assert(o ~= nil and o.name == 'A')\n"
      "local c = Scene.CreatePrimitive('cube', 'Novo'); c.position = Vec3(5, 0, 0)\n"
      "assert(Scene.Find('Novo').position.x == 5)\n"
      "local v = Vec3(3, 4, 0); assert(v:Length() == 5 and (v * 2).x == 6 and (2 * v).y == 8)\n"
      "o.rotation = Vec3(0, 90, 0); assert(math.abs(o.forward.x - 1) < 1e-4)\n"
      "c:Destroy(); assert(not c:IsValid())\n"
      "Game.data.pontos = 3\n", "teste", err));
    CHECK(sc.FindGameObject("Novo") == nullptr);
    CHECK(!scripts.RunString("Scene.Find('A'):Rotate()", "chamada_errada", err) && err.find("chamada_errada") != std::string::npos);
    std::string err2;
    CHECK(!scripts.RunString("local c = Scene.Create('Temp'); c:Destroy(); local n = c.name", "usar_destruido", err2) &&
          err2.find("destruido") != std::string::npos && err2.find("usar_destruido:1") != std::string::npos);
    // input: tecla segurada chega ao script
    SDL_Event key{}; key.type = SDL_EVENT_KEY_DOWN; key.key.scancode = SDL_SCANCODE_W; key.key.down = true;
    input.ProcessEvent(key);
    CHECK(scripts.RunString("assert(Input.IsKeyDown('W') and Input.GetAxis('Vertical') == 1 and not Input.IsKeyDown('S'))", "input", err));
    // recarga ao salvar: codigo novo, mesmo estado
    write(sobe,
      "local Sobe = { props = { velocidade = 2.0, extra = 7 } }\n"
      "function Sobe:Update(dt) self.object:Set('versao', 2); self.object:Set('extra', self.extra) end\n"
      "return Sobe\n");
    fs::last_write_time(sobe, fs::last_write_time(sobe) + std::chrono::seconds(5));
    CHECK(scripts.ReloadChangedScripts() == 1);
    const float before2 = b.GetTransform().position.y;
    scripts.Update(0.1f);
    CHECK(b.GetFloat("versao", 0.0f) == 2.0f && b.GetFloat("extra", 0.0f) == 7.0f && b.GetTransform().position.y == before2);
    // erro de sintaxe ao salvar: avisa e mantem a versao anterior
    write(sobe, "local Sobe = {\n  x = \nreturn Sobe\n");
    fs::last_write_time(sobe, fs::last_write_time(sobe) + std::chrono::seconds(10));
    const size_t errorsBefore = errors.size();
    CHECK(scripts.ReloadChangedScripts() == 0 && errors.size() == errorsBefore + 1 && errors.back().find("Sobe.lua:") != std::string::npos);
    b.SetProperty("versao", 0.0f); scripts.Update(0.1f); CHECK(b.GetFloat("versao", 0.0f) == 2.0f);
    // objeto criado depois ganha o script no proximo Update
    GameObject& c2 = sc.CreateGameObject("C"); c2.SetScript(quebrado);
    scripts.Update(0.1f);
    CHECK(errors.back().find("'C'") != std::string::npos);
    // colisao chega ao OnCollisionEnter
    scripts.Stop();
    write(sobe,
      "local Sobe = {}\n"
      "function Sobe:OnCollisionEnter(outro) self.object:Set('bateu', outro.name) end\n"
      "return Sobe\n");
    fs::last_write_time(sobe, fs::last_write_time(sobe) + std::chrono::seconds(15));
    scripts.ReloadChangedScripts();
    Scene fis; ScriptSystem s2; ScriptServices sv; sv.onError = [&errors](const std::string& m) { errors.push_back(m); };
    CHECK(s2.Initialize(fis, sv));
    GameObject& chao = fis.CreateGameObject("Chao"); chao.SetBoxCollider({10, 0.5f, 10}); chao.GetTransform().SetPosition({0, -0.5f, 0});
    GameObject& caixa = fis.CreateGameObject("Caixa"); caixa.SetBoxCollider({0.5f, 0.5f, 0.5f}); caixa.SetBodyType(BodyType::Dynamic);
    caixa.GetTransform().SetPosition({0, 2, 0}); caixa.SetScript(sobe);
    s2.Start();
    for (int i = 0; i < 120; ++i) { s2.Update(1.0f / 60.0f); fis.Update(1.0f / 60.0f); }
    CHECK(caixa.GetString("bateu", "") == "Chao");
    scripts.Shutdown(); s2.Shutdown();
    // modelo de script novo abre sem erro
    const std::string novo = (dir / "Novo.lua").string();
    CHECK(ScriptSystem::WriteTemplate(novo, "Novo"));
    ScriptSystem s3; Scene s3c; CHECK(s3.Initialize(s3c, sv) && s3.GetScriptProperties(novo, props, err) && props.size() == 1);
    fs::remove_all(dir);
    std::cout << "19 scripts Lua " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 20. scripts de exemplo jogando sozinhos: plataforma (andar, pular, moeda, inimigo, porta, chegada) e menu
    const int before = fails;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    Scene sc; Input input; std::vector<std::string> errors; std::string loaded; float mouseX = 0, mouseY = 0;
    ScriptServices sv; sv.input = &input;
    sv.onError = [&errors](const std::string& m) { errors.push_back(m); std::cout << m << "\n"; };
    sv.loadScene = [&loaded](const std::string& p) { loaded = p; };
    sv.viewSize = [](float& w, float& h) { w = 1280; h = 720; };
    sv.mousePosition = [&](float& x, float& y) { x = mouseX; y = mouseY; };
    const std::string saves20 = (std::filesystem::temp_directory_path() / "vertex_teste_saves20").string();
    std::filesystem::remove_all(saves20);
    sv.saveFolder = [saves20]() { return saves20; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    CHECK(SceneSerializer::LoadScene(sc, "Assets/Scenes/plataforma.vscene", na));
    scripts.Start();
    auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
    auto frames = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
    GameObject* jogador = sc.FindGameObject("Jogador");
    CHECK(jogador && scripts.HasRunningScripts());
    frames(30); // assenta no chao
    const Vector3 inicio = jogador->GetWorldPosition();
    key(SDL_SCANCODE_W, true); frames(60); key(SDL_SCANCODE_W, false);
    const Vector3 andou = jogador->GetWorldPosition();
    std::cout << "20 jogador: z " << inicio.z << " -> " << andou.z << ", camera a " << (sc.GetCamera().GetPosition() - andou).Length() << " m\n";
    CHECK(andou.z < inicio.z - 2.0f);                                       // W anda para a frente da camera
    CHECK((sc.GetCamera().GetPosition() - andou).Length() < 10.0f);          // a camera seguiu
    frames(10);
    key(SDL_SCANCODE_SPACE, true); frames(1); key(SDL_SCANCODE_SPACE, false);
    CHECK(jogador->GetBody().velocity.y > 3.0f);                             // pulou
    frames(90);
    // moeda: encostar soma 1 e ela some
    GameObject* moeda = sc.FindGameObject("Moeda");
    const Vector3 lugarMoeda = moeda->GetWorldPosition();
    jogador->GetTransform().SetPosition(lugarMoeda + Vector3(0, 0.1f, 0.6f)); jogador->GetBody().velocity = Vector3(0, 0, -2);
    frames(30);
    std::string err;
    CHECK(scripts.RunString("assert(Game.data.moedas == 1, 'moedas=' .. tostring(Game.data.moedas))", "moeda", err));
    if (!err.empty()) std::cout << err << "\n";
    // inimigo: persegue e, ao encostar, o jogador perde uma vida e volta ao inicio
    GameObject* inimigo = sc.FindGameObject("Inimigo");
    jogador->GetTransform().SetPosition(inimigo->GetWorldPosition() + Vector3(3.0f, 0.3f, 0)); jogador->GetBody().velocity = Vector3(0,0,0);
    frames(8);
    CHECK(inimigo->GetBody().velocity.x > 1.0f);                             // correu na direcao do jogador
    frames(150);
    CHECK(scripts.RunString("assert(Scene.Find('Jogador').script.vidasRestantes == 2)", "inimigo", err));
    if (!err.empty()) std::cout << err << "\n";
    CHECK((jogador->GetWorldPosition() - inicio).Length() < 1.5f);           // renasceu no comeco
    // porta: com 4 moedas abre quando chega perto
    GameObject* porta = sc.FindGameObject("Porta");
    const float portaY = porta->GetWorldPosition().y;
    CHECK(scripts.RunString("Game.data.moedas = 4", "porta", err));
    jogador->GetTransform().SetPosition(Vector3(0, 4.8f, -31.4f)); jogador->GetBody().velocity = Vector3(0,0,0);
    frames(120);
    CHECK(porta->GetWorldPosition().y > portaY + 2.0f);
    // chegada: entrar na bandeira mostra a vitoria e depois troca para o menu
    jogador->GetTransform().SetPosition(Vector3(0, 5.0f, -36.5f)); jogador->GetBody().velocity = Vector3(0,0,0);
    frames(240);
    CHECK(loaded == "Assets/Scenes/menu.vscene");
    // queda no vazio tambem tira vida
    CHECK(scripts.RunString("assert(Scene.Find('Jogador').script.vidasRestantes == 2)", "antes_queda", err));
    jogador->GetTransform().SetPosition(Vector3(30, -20, 0)); frames(2);
    CHECK(scripts.RunString("assert(Scene.Find('Jogador').script.vidasRestantes == 1)", "queda", err));
    // menu: clicar em "Jogar" pede a cena do jogo
    scripts.Stop(); loaded.clear();
    CHECK(SceneSerializer::LoadScene(sc, "Assets/Scenes/menu.vscene", na));
    scripts.Start(); frames(2);
    mouseX = 640; mouseY = 720 * 0.45f + 28;   // meio do botao Jogar
    SDL_Event click{}; click.type = SDL_EVENT_MOUSE_BUTTON_DOWN; click.button.button = SDL_BUTTON_LEFT; click.button.down = true; input.ProcessEvent(click);
    scripts.Update(1.0f / 60.0f);
    CHECK(loaded == "Assets/Scenes/plataforma.vscene");
    CHECK(errors.empty());
    scripts.Shutdown();
    std::cout << "20 scripts de exemplo jogando " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 21. exportar: game.vgame, Data.vpak e "so os assets usados"
    namespace fs = std::filesystem;
    using namespace VertexEditor;
    const int before = fails;
    const fs::path base = fs::temp_directory_path() / "vertex_teste_export";
    fs::remove_all(base);
    const fs::path proj = base / "Projeto", engine = base / "Engine";
    auto write = [](const fs::path& p, const std::string& text) { fs::create_directories(p.parent_path()); std::ofstream f(p, std::ios::binary); f << text; };
    // manifesto
    GameManifest m; m.name = "Aventura: a volta!"; m.startScene = "Scenes/a.vscene"; m.width = 800; m.fullscreen = true;
    GameManifest m2; std::string err;
    CHECK(m2.LoadFromJson(m.ToJson(), err) && m2.name == m.name && m2.width == 800 && m2.fullscreen && m2.startScene == "Scenes/a.vscene");
    CHECK(GameManifest::SafeFileName("Aventura: a volta!") == "Aventura_a_volta" && GameManifest::SafeFileName("***") == "Jogo");
    CHECK(!m2.LoadFromJson("{\"format\":\"vertex-scene\"}", err));
    // projeto falso: cena -> modelo .obj (+.mtl -> textura) e .gltf (+.bin); script -> som da engine; prefab
    write(proj / "Scenes/a.vscene", R"({"format":"vertex-scene","objects":[
      {"name":"Casa","mesh":{"model":"Assets/Models/casa.obj"},"material":{"texture":"Assets/Textures/parede.png"}},
      {"name":"Caixa","mesh":{"model":"Assets/Models/caixa.gltf"},"script":"Assets/Scripts/s.lua"},
      {"name":"Robo","material":{"texture":"Assets/Models/robo.glb#image0"},"properties":{"som":"Assets/Sounds/sumiu.wav"}}]})");
    write(proj / "Assets/Models/casa.obj", "mtllib casa.mtl\nv 0 0 0\n");
    write(proj / "Assets/Models/casa.mtl", "newmtl a\nmap_Kd -s 1 1 1 tex/telha.png\n");
    write(proj / "Assets/Models/tex/telha.png", "png");
    write(proj / "Assets/Models/caixa.gltf", R"({"buffers":[{"uri":"caixa%20dados.bin"}],"images":[{"uri":"data:image/png;base64,AAAA"}]})");
    write(proj / "Assets/Models/caixa dados.bin", "bin");
    write(proj / "Assets/Models/robo.glb", "glb");
    write(proj / "Assets/Textures/parede.png", "png");
    write(proj / "Assets/Textures/nao_usada.png", "png");            // ninguem cita: fica de fora
    write(proj / "Assets/Scripts/s.lua", "-- Audio.Play('Assets/Sounds/comentario.wav')\nlocal S = {}\nfunction S:Start() Audio.Play(\"Assets/Sounds/moeda.wav\") Scene.Spawn('Prefabs/p.vprefab') end\nreturn S\n");
    write(proj / "Prefabs/p.vprefab", R"({"format":"vertex-prefab","objects":[{"name":"P","material":{"texture":"Assets/Textures/prefab.png"}}]})");
    write(proj / "Assets/Textures/prefab.png", "png");
    write(proj / "Build/Velho/lixo.vscene", "{}");                    // pasta de build: ignorada
    write(engine / "Assets/Sounds/moeda.wav", "wav");                  // som de exemplo da engine
    write(engine / "Shaders/basic.vert", "glsl");
    write(engine / "Shaders/spirv/basic/vert.spv", "spv");             // SPIR-V do Vulkan vai junto
    write(engine / "Shaders/spirv/basic/gl/vert.spv", "spv");
    write(engine / "Shaders/spirv/basic/reflection.txt", "refl");
    write(engine / "Shaders/spirv/basic/vulkan.vert", "glsl");         // passo do build: fica de fora
    ExportOptions options; options.projectRoot = proj.string(); options.engineFolder = engine.string();
    options.outputFolder = (base / "Saida/Jogo").string(); options.manifest = m;
    std::vector<std::string> missing;
    const std::vector<ExportedFile> files = CollectGameFiles(options, missing);
    auto has = [&files](const std::string& n) { for (auto& f : files) if (f.name == n) return true; return false; };
    CHECK(has("Scenes/a.vscene") && has("Assets/Models/casa.obj") && has("Assets/Models/casa.mtl") && has("Assets/Models/tex/telha.png"));
    CHECK(has("Assets/Models/caixa.gltf") && has("Assets/Models/caixa dados.bin") && has("Assets/Models/robo.glb"));
    CHECK(has("Assets/Scripts/s.lua") && has("Assets/Sounds/moeda.wav") && has("Prefabs/p.vprefab") && has("Assets/Textures/prefab.png"));
    CHECK(has("Shaders/spirv/basic/vert.spv") && has("Shaders/spirv/basic/gl/vert.spv") && has("Shaders/spirv/basic/reflection.txt") && !has("Shaders/spirv/basic/vulkan.vert"));
    CHECK(has("Shaders/basic.vert") && !has("Assets/Textures/nao_usada.png") && !has("Build/Velho/lixo.vscene") && !has("Assets/Sounds/comentario.wav"));
    CHECK(missing.size() == 1 && missing[0] == "Assets/Sounds/sumiu.wav");
    for (auto& f : files) if (f.name == "Assets/Sounds/moeda.wav") CHECK(f.fromEngine);
    // pacote: grava, lista e extrai igual
    std::vector<AssetPack::Entry> entries;
    for (auto& f : files) { AssetPack::Entry e; e.name = f.name; e.source = f.source; entries.push_back(e); }
    const std::string pack = (base / "Data.vpak").string();
    CHECK(AssetPack::Write(pack, entries, err));
    std::vector<AssetPack::Entry> listed; CHECK(AssetPack::List(pack, listed, err) && listed.size() == entries.size());
    int count = 0; CHECK(AssetPack::Extract(pack, (base / "Extraido").string(), err, &count) && count == static_cast<int>(entries.size()));
    { std::ifstream f(base / "Extraido/Assets/Models/caixa dados.bin"); std::string t; std::getline(f, t); CHECK(t == "bin"); }
    std::vector<AssetPack::Entry> bad = { { "../fora.txt", (proj / "Scenes/a.vscene").string(), 0 } };
    CHECK(!AssetPack::Write((base / "ruim.vpak").string(), bad, err));
    { std::ofstream f(base / "cortado.vpak", std::ios::binary); f << "VPAK"; }
    CHECK(!AssetPack::Extract((base / "cortado.vpak").string(), (base / "x").string(), err));
    // instalador
    const std::string iss = MakeInstallerScript(m, "Jogo");
    CHECK(iss.find("Aventura_a_volta.exe") != std::string::npos && iss.find("Source: \"Jogo\\*\"") != std::string::npos);
    fs::remove_all(base);
    std::cout << "21 exportar " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 22. colisores novos, animacao com esqueleto e controlador de personagem
    const int before = fails;
    { // capsula e cilindro caem sobre um chao feito com colisor de MALHA
      Scene s;
      GameObject& floor = s.CreateGameObject("Chao"); floor.SetPrimitive(MeshSource::Plane(20)); CHECK(floor.SetMeshCollider());
      GameObject& cap = s.CreateGameObject("Capsula"); cap.SetCapsuleCollider(0.3f, 0.5f); cap.SetBodyType(BodyType::Dynamic); cap.GetBody().freezeRotation = true; cap.GetTransform().SetPosition({0,3,0});
      GameObject& cyl = s.CreateGameObject("Cilindro"); cyl.SetCylinderCollider(0.4f, 0.6f); cyl.SetBodyType(BodyType::Dynamic); cyl.GetTransform().SetPosition({3,3,0});
      Run(s, 3);
      std::cout << "22 capsula y=" << cap.GetTransform().position.y << " cilindro y=" << cyl.GetTransform().position.y << "\n";
      CHECK(std::fabs(cap.GetTransform().position.y - 0.8f) < 0.05f && cap.GetBody().grounded);
      CHECK(std::fabs(cyl.GetTransform().position.y - 0.6f) < 0.05f && cyl.GetBody().grounded);
      // ajustar a malha + salvar/carregar
      GameObject& barril = s.CreateGameObject("Barril"); barril.SetPrimitive(MeshSource::Cube()); CHECK(barril.FitCylinderColliderToMesh());
      CHECK(std::fabs(barril.GetCollider().radius - 1.0f) < 1e-4f && std::fabs(barril.GetCollider().halfHeight - 1.0f) < 1e-4f);
      CHECK(barril.FitCapsuleColliderToMesh() && std::fabs(barril.GetCollider().halfHeight) < 1e-4f);
      struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      Scene t; CHECK(SceneSerializer::LoadSceneFromString(t, SceneSerializer::SaveSceneToString(s), na, "colisores"));
      CHECK(t.FindGameObject("Chao") && t.FindGameObject("Chao")->GetCollider().shape == ColliderShape::Mesh);
      CHECK(t.FindGameObject("Capsula") && t.FindGameObject("Capsula")->GetCollider().shape == ColliderShape::Capsule && std::fabs(t.FindGameObject("Capsula")->GetCollider().halfHeight - 0.5f) < 1e-4f);
      CHECK(t.FindGameObject("Cilindro") && t.FindGameObject("Cilindro")->GetCollider().shape == ColliderShape::Cylinder);
    }
    { // esqueleto + animacoes do boneco de teste
      Model boneco;
      CHECK(GltfLoader::Load("Assets/Models/boneco.glb", boneco));
      CHECK(boneco.animation && boneco.animation->skeleton.joints.size() == 7 && boneco.animation->clips.size() == 3);
      CHECK(boneco.parts.size() == 2 && boneco.parts[0].mesh.IsSkinned());
      if (boneco.animation) {
        const AnimationSet& set = *boneco.animation;
        CHECK(set.FindClip("Idle") >= 0 && set.FindClip("Walk") >= 0 && set.FindClip("Jump") >= 0);
        CHECK(set.skeleton.joints[0].name == "Hips" && set.skeleton.joints[0].parent == -1);
        const int leg = set.skeleton.Find("LegL"); CHECK(leg > 0 && set.skeleton.joints[leg].parent == 0);
        // pe da perna esquerda, ja na pose de descanso
        const Vector3 foot(0.12f, 0.1f, 0.0f);
        Animator a; a.SetData(boneco.animation, "Assets/Models/boneco.glb");
        CHECK(a.defaultClip == "Idle");
        a.playOnStart = false; a.Update(0.1f);
        CHECK(!a.IsPlaying() && a.GetBoneMatrices().size() == 7 && (a.GetBoneMatrices()[leg].TransformPoint(foot) - foot).Length() < 1e-4f); // descanso = identidade
        CHECK(a.Play("Walk", 0.0f)); a.Update(0.2f); // 1/4 do passo: perna 35 graus para frente
        const Vector3 walk = a.GetBoneMatrices()[leg].TransformPoint(foot);
        CHECK(walk.z < -0.4f && walk.y > 0.2f); // girou 35 graus em X
        CHECK(!a.Play("Nada"));
        // troca suave: no meio da troca a perna fica entre as duas poses
        a.loop = false; CHECK(a.Play("Jump", 0.4f)); a.Update(0.2f);
        const Vector3 middle = a.GetBoneMatrices()[leg].TransformPoint(foot);
        a.Update(0.4f);
        const Vector3 jump = a.GetBoneMatrices()[leg].TransformPoint(foot);
        std::cout << "22 pe: andando z=" << walk.z << " meio da troca z=" << middle.z << " pulando z=" << jump.z << "\n";
        CHECK(a.GetCurrentName() == "Jump" && middle.z > walk.z + 0.05f && middle.z < jump.z - 0.05f);
        a.Stop(0.0f); a.Update(0.1f); CHECK((a.GetBoneMatrices()[leg].TransformPoint(foot) - foot).Length() < 1e-4f);
      }
      // animador vai e volta do arquivo de cena (o esqueleto vem do modelo)
      struct OneModel : AssetProvider { Model* m; Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string& p) override { return p == "Assets/Models/boneco.glb" ? m : nullptr; } } one; one.m = &boneco;
      Scene s; GameObject& o = s.CreateGameObject("Boneco"); o.SetAnimator(boneco.animation, "Assets/Models/boneco.glb");
      o.GetAnimator().defaultClip = "Walk"; o.GetAnimator().speed = 1.5f;
      GameObject& part = s.CreateGameObject("Parte"); part.SetParent(&o); part.SetMesh(boneco.parts[0].mesh, MeshSource::FromModel("Assets/Models/boneco.glb", boneco.parts[0].name, 0));
      CHECK(part.FindAnimatorInParents() == &o.GetAnimator());
      Scene t; CHECK(SceneSerializer::LoadSceneFromString(t, SceneSerializer::SaveSceneToString(s), one, "animador"));
      GameObject* lido = t.FindGameObject("Boneco");
      CHECK(lido && lido->HasAnimator() && lido->GetAnimator().defaultClip == "Walk" && lido->GetAnimator().speed == 1.5f);
      if (lido) { t.Update(0.1f); CHECK(lido->GetAnimator().GetCurrentName() == "Walk"); } // toca sozinho ao iniciar
    }
    { // controlador de personagem: anda, sobe degrau e rampa, nao sobe parede inclinada, pula, gatilho
      Scene s;
      GameObject& floor = s.CreateGameObject("Chao"); floor.SetBoxCollider({50,0.5f,50},{0,-0.5f,0});
      GameObject& step = s.CreateGameObject("Degrau"); step.SetBoxCollider({1,0.125f,3}); step.GetTransform().SetPosition({3,0.125f,0});
      GameObject& step2 = s.CreateGameObject("Degrau2"); step2.SetBoxCollider({1,0.125f,3}); step2.GetTransform().SetPosition({5,0.375f,0});
      GameObject& ramp = s.CreateGameObject("Rampa"); ramp.SetBoxCollider({3,0.1f,2}); ramp.GetTransform().SetPosition({0,0.9f,8}); ramp.GetTransform().SetRotation({Radians(-30),0,0});
      GameObject& wall = s.CreateGameObject("Ingreme"); wall.SetBoxCollider({3,0.1f,2}); wall.GetTransform().SetPosition({10,1.5f,8}); wall.GetTransform().SetRotation({Radians(-70),0,0});
      GameObject& coin = s.CreateGameObject("Moeda"); coin.SetBoxCollider({0.3f,0.5f,0.3f}); coin.SetTrigger(true); coin.GetTransform().SetPosition({1.5f,0.8f,0});
      GameObject& p = s.CreateGameObject("Jogador"); p.SetCapsuleCollider(0.3f, 0.5f); p.SetBodyType(BodyType::Character); p.GetTransform().SetPosition({0,0.85f,0});
      int coins = 0; p.SetOnCollisionEnter([&](GameObject&, GameObject& o){ if (&o == &coin) coins++; });
      Vector3 want(0,0,0);
      p.SetUpdateCallback([&](GameObject& self, float){ RigidBody& b = self.GetBody(); b.velocity.x = want.x; b.velocity.z = want.z; });
      Run(s, 0.5f);
      CHECK(p.GetBody().grounded && std::fabs(p.GetTransform().position.y - 0.8f) < 0.05f);
      want = Vector3(2,0,0); Run(s, 2.4f);
      const Vector3 top = p.GetTransform().position;
      std::cout << "22 personagem nos degraus: x=" << top.x << " y=" << top.y << " moedas=" << coins << "\n";
#ifdef VERTEX_USE_JOLT
      CHECK(top.x > 4.5f && std::fabs(top.y - 1.3f) < 0.06f && p.GetBody().grounded); // subiu 2 degraus de 25 cm
#endif
      CHECK(coins == 1); // o gatilho no caminho avisou (e nao bloqueou)
      // rampa de 30 graus: sobe; de 70 graus: nao sobe (maximo 50)
      p.GetTransform().SetPosition({0,0.85f,4}); p.GetBody().velocity = Vector3(0,0,0); want = Vector3(0,0,0); Run(s, 0.3f);
      want = Vector3(0,0,2); Run(s, 2.5f);
      const float rampY = p.GetTransform().position.y;
      p.GetTransform().SetPosition({10,0.85f,4}); p.GetBody().velocity = Vector3(0,0,0); want = Vector3(0,0,0); Run(s, 0.3f);
      want = Vector3(0,0,2); Run(s, 2.5f);
      const float wallY = p.GetTransform().position.y;
      std::cout << "22 rampa 30 graus y=" << rampY << ", rampa 70 graus y=" << wallY << "\n";
#ifdef VERTEX_USE_JOLT
      CHECK(rampY > 1.6f && wallY < 1.0f);
#endif
      // pulo: so do chao, sobe e volta
      want = Vector3(0,0,0); p.GetTransform().SetPosition({-5,0.85f,0}); p.GetBody().velocity = Vector3(0,0,0); Run(s, 0.3f);
      CHECK(p.GetBody().grounded);
      p.GetBody().velocity.y = 5; float maxY = 0; for (int i = 0; i < 120; ++i) { s.Update(1/60.f); maxY = std::max(maxY, p.GetTransform().position.y); }
      std::cout << "22 pulo do personagem: altura " << maxY - 0.8f << "\n";
      CHECK(std::fabs((maxY - 0.8f) - 1.27f) < 0.15f && p.GetBody().grounded && std::fabs(p.GetTransform().position.y - 0.8f) < 0.05f);
      // empurra uma caixa dinamica
      GameObject& box = s.CreateGameObject("Caixa"); box.SetBoxCollider({0.3f,0.3f,0.3f}); box.SetBodyType(BodyType::Dynamic); box.GetTransform().SetPosition({-3.5f,0.3f,0});
      want = Vector3(1.5f,0,0); Run(s, 2.0f);
      std::cout << "22 caixa empurrada para x=" << box.GetTransform().position.x << "\n";
      CHECK(box.GetTransform().position.x > -3.0f);
      // salva/carrega o tipo Character
      p.GetBody().stepHeight = 0.4f;
      struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      Scene t; CHECK(SceneSerializer::LoadSceneFromString(t, SceneSerializer::SaveSceneToString(s), na, "personagem"));
      CHECK(t.FindGameObject("Jogador") && t.FindGameObject("Jogador")->GetBody().type == BodyType::Character && std::fabs(t.FindGameObject("Jogador")->GetBody().stepHeight - 0.4f) < 1e-4f);
    }
    { // cena de exemplo: personagem.vscene jogando sozinha (controlador + animacoes trocando pelo script)
      struct RealAssets : AssetProvider { std::map<std::string, std::unique_ptr<Model>> models;
        Texture* LoadTexture(const std::string&) override { return nullptr; }
        const Model* LoadModel(const std::string& path) override { auto it = models.find(path); if (it != models.end()) return it->second.get();
          auto m = std::make_unique<Model>(); if (!GltfLoader::Load(path, *m)) return nullptr; return (models[path] = std::move(m)).get(); } } ra;
      Scene sc; Input input; ScriptServices sv; sv.input = &input;
      sv.onError = [](const std::string& m) { std::cout << m << "\n"; fails++; };
      sv.viewSize = [](float& w, float& h) { w = 1280; h = 720; };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
      CHECK(SceneSerializer::LoadScene(sc, "Assets/Scenes/personagem.vscene", ra));
      scripts.Start();
      auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
      auto frames = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
      GameObject* j = sc.FindGameObject("Jogador"); GameObject* m = sc.FindGameObject("HeroiModelo");
      CHECK(j && m && m->HasAnimator());
      if (j && m) {
        frames(30);
        CHECK(j->GetBody().grounded && m->GetAnimator().GetCurrentName() == "Idle");
        key(SDL_SCANCODE_W, true); frames(40);
        CHECK(m->GetAnimator().GetCurrentName() == "Walk" && j->GetWorldPosition().z < 2.0f);
        key(SDL_SCANCODE_SPACE, true); frames(1); key(SDL_SCANCODE_SPACE, false); frames(10);
        CHECK(!j->GetBody().grounded && m->GetAnimator().GetCurrentName() == "Jump");
        key(SDL_SCANCODE_W, false); frames(90);
        std::cout << "22 personagem.vscene: z=" << j->GetWorldPosition().z << " animacao=" << m->GetAnimator().GetCurrentName() << "\n";
        CHECK(j->GetBody().grounded && m->GetAnimator().GetCurrentName() == "Idle");
      }
    }
    std::cout << "22 colisores/animacao/personagem " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 23. visual: particulas, materiais (relevo, brilho, transparencia), sombra das luzes, ceu, nevoa e pos-processamento em arquivo
    const int before = fails;
    namespace fs = std::filesystem;
    { // particulas
      Scene s;
      GameObject& fogo = s.CreateGameObject("Fogo");
      ParticleEmitter& e = fogo.AddParticles(ParticleEmitter::Preset("fogo"));
      CHECK(fogo.HasParticles() && e.settings.rate == 60.0f && e.settings.blend == ParticleBlend::Additive);
      for (int i = 0; i < 60; ++i) s.Update(1.0f / 60.0f);
      const size_t vivas = e.GetCount();
      bool idades = true; for (const Particle& p : e.GetParticles()) idades = idades && p.age < p.lifetime;
      std::cout << "23 fogo: " << vivas << " particulas vivas depois de 1 s\n";
      CHECK(vivas >= 40 && vivas <= 61 && idades);
      bool subindo = true; for (const Particle& p : e.GetParticles()) subindo = subindo && p.position.y > -0.25f;
      CHECK(subindo);
      e.Stop(); for (int i = 0; i < 90; ++i) s.Update(1.0f / 60.0f);
      CHECK(e.GetCount() == 0 && !e.IsPlaying());       // parou: as que existiam acabaram
      e.Emit(10); CHECK(e.GetCount() == 10);
      e.Clear(); CHECK(e.GetCount() == 0);
      // rajada unica (explosao): solta tudo de uma vez e para sozinha
      GameObject& boom = s.CreateGameObject("Boom"); ParticleEmitter& b = boom.AddParticles(ParticleEmitter::Preset("explosao"));
      s.Update(1.0f / 60.0f);
      CHECK(b.GetCount() == 120);
      for (int i = 0; i < 90; ++i) s.Update(1.0f / 60.0f);
      CHECK(b.GetCount() == 0 && !b.IsPlaying());
      // limite maximo e espaco do mundo x local
      GameObject& chuva = s.CreateGameObject("Chuva"); ParticleSettings cs = ParticleEmitter::Preset("chuva"); cs.maxParticles = 50;
      chuva.AddParticles(cs); for (int i = 0; i < 30; ++i) s.Update(1.0f / 60.0f);
      CHECK(chuva.GetParticles().GetCount() == 50);
      GameObject& m = s.CreateGameObject("Mundo"); ParticleSettings ms; ms.rate = 0; ms.burst = 5; ms.speedMin = ms.speedMax = 0; ms.emitRadius = 0; ms.lifetimeMin = ms.lifetimeMax = 10;
      m.AddParticles(ms); s.Update(0.01f);
      m.GetTransform().SetPosition({ 5, 0, 0 }); s.Update(0.01f);
      CHECK(m.GetParticles().GetCount() == 5 && std::fabs(m.GetParticles().GetParticles()[0].position.x) < 1e-4f); // ficou onde nasceu
    }
    { // materiais e ambiente: salvar -> abrir -> salvar da o mesmo texto
      struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      Scene a;
      GameObject& vidro = a.CreateGameObject("Vidro"); vidro.SetPrimitive(MeshSource::Cube());
      MaterialSurface& v = vidro.GetMaterial().GetSurface();
      v.alphaMode = AlphaMode::Blend; v.opacity = 0.3f; v.doubleSided = true; v.tilingU = 4; v.tilingV = 2;
      v.normalMap.source = "Assets/Textures/tijolo_normal.png"; v.normalStrength = 0.5f;
      v.metalRoughMap.source = "Assets/Textures/painel_metalrough.png";
      v.emissionMap.source = "Assets/Textures/painel_brilho.png"; v.emissionColor = Vector3(1, 0.5f, 0); v.emissionStrength = 4;
      GameObject& grade = a.CreateGameObject("Grade"); grade.SetPrimitive(MeshSource::Plane(2)); grade.GetMaterial().GetSurface().alphaMode = AlphaMode::Cutout; grade.GetMaterial().GetSurface().alphaCutoff = 0.3f;
      GameObject& luz = a.CreateGameObject("Luz"); Light l; l.type = LightType::Spot; l.castShadows = true; luz.SetLight(l);
      GameObject& fumaca = a.CreateGameObject("Fumaca"); fumaca.AddParticles(ParticleEmitter::Preset("fumaca")).settings.texturePath = "Assets/Textures/fumaca.png";
      a.GetSky().mode = SkyMode::Gradient; a.GetSky().topColor = Vector3(0.1f, 0.2f, 0.9f); a.GetSky().intensity = 1.5f; a.GetSky().reflections = false;
      a.GetFog().enabled = true; a.GetFog().start = 5; a.GetFog().end = 50;
      a.GetPostProcess().bloomIntensity = 0.9f; a.GetPostProcess().antiAliasing = false; a.GetPostProcess().vignette = 0.4f; a.GetPostProcess().exposure = 1.3f;
      const std::string text1 = SceneSerializer::SaveSceneToString(a);
      Scene b; CHECK(SceneSerializer::LoadSceneFromString(b, text1, na, "visual"));
      const std::string text2 = SceneSerializer::SaveSceneToString(b);
      CHECK(text1 == text2);
      GameObject* vb = b.FindGameObject("Vidro");
      CHECK(vb && vb->GetMaterial().GetSurface().alphaMode == AlphaMode::Blend && std::fabs(vb->GetMaterial().GetSurface().opacity - 0.3f) < 1e-5f &&
            vb->GetMaterial().GetSurface().doubleSided && vb->GetMaterial().GetSurface().tilingU == 4.0f &&
            vb->GetMaterial().GetSurface().normalMap.source == "Assets/Textures/tijolo_normal.png" &&   // guardado mesmo sem a imagem
            vb->GetMaterial().GetSurface().emissionStrength == 4.0f);
      CHECK(b.FindGameObject("Grade") && b.FindGameObject("Grade")->GetMaterial().GetSurface().alphaMode == AlphaMode::Cutout);
      CHECK(b.FindGameObject("Luz") && b.FindGameObject("Luz")->GetLight().castShadows);
      CHECK(b.FindGameObject("Fumaca") && b.FindGameObject("Fumaca")->HasParticles() &&
            b.FindGameObject("Fumaca")->GetParticles().settings.blend == ParticleBlend::Alpha &&
            b.FindGameObject("Fumaca")->GetParticles().settings.texturePath == "Assets/Textures/fumaca.png");
      CHECK(b.GetSky().mode == SkyMode::Gradient && b.GetSky().intensity == 1.5f && !b.GetSky().reflections);
      CHECK(b.GetFog().enabled && b.GetFog().end == 50.0f && b.GetPostProcess().vignette == 0.4f && !b.GetPostProcess().antiAliasing);
      // cena antiga (sem ceu/nevoa): volta ao padrao, nao herda da anterior
      CHECK(SceneSerializer::LoadSceneFromString(b, R"({"format":"vertex-scene","version":1,"environment":{"background":[0,0,0]},"objects":[]})", na, "antiga"));
      CHECK(b.GetSky().mode == SkyMode::Color && !b.GetFog().enabled && b.GetPostProcess().antiAliasing);
    }
    { // glTF com normal map, metal/aspereza, brilho e transparencia
      Model painel;
      CHECK(GltfLoader::Load("Assets/Models/painel.gltf", painel));
      CHECK(painel.parts.size() == 1);
      if (!painel.parts.empty()) {
        const ModelPart& p = painel.parts[0];
        CHECK(p.normalTexturePath == "Assets/Textures/tijolo_normal.png" && std::fabs(p.normalScale - 0.8f) < 1e-5f);
        CHECK(p.metalRoughTexturePath == "Assets/Textures/painel_metalrough.png" && p.emissiveTexturePath == "Assets/Textures/painel_brilho.png");
        CHECK(std::fabs(p.emissive.y - 0.9f) < 1e-5f && std::fabs(p.emissiveStrength - 3.0f) < 1e-5f);
        CHECK(p.alphaMode == AlphaMode::Blend && std::fabs(p.alpha - 0.4f) < 1e-5f && p.doubleSided);
      }
      // OBJ: map_Bump, Ke e d
      const fs::path dir = fs::temp_directory_path() / "vertex_teste_obj";
      fs::create_directories(dir);
      { std::ofstream f(dir / "m.mtl"); f << "newmtl Vidro\nKd 1 1 1\nd 0.25\nKe 0 1 0\nmap_Bump -bm 1 normal.png\n"; }
      { std::ofstream f(dir / "m.obj"); f << "mtllib m.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl Vidro\nf 1 2 3\n"; }
      Model obj;
      CHECK(ObjLoader::Load((dir / "m.obj").string(), obj) && obj.parts.size() == 1);
      if (!obj.parts.empty()) {
        CHECK(obj.parts[0].alphaMode == AlphaMode::Blend && std::fabs(obj.parts[0].alpha - 0.25f) < 1e-5f);
        CHECK(obj.parts[0].emissive.y == 1.0f && obj.parts[0].normalTexturePath.find("normal.png") != std::string::npos);
      }
      fs::remove_all(dir);
    }
    { // Lua: particulas, transparencia e nevoa pelo script
      const fs::path dir = fs::temp_directory_path() / "vertex_teste_visual";
      fs::create_directories(dir);
      const std::string path = (dir / "Efeitos.lua").string();
      { std::ofstream f(path); f << "local E = {}\nfunction E:Start()\n  self.object:SetParticles('faiscas')\n  self.object:EmitParticles(7)\n"
                                  "  self.object.opacity = 0.5\n  self.object.emission = Vec3(1, 0, 0)\n  Scene.SetFog(true, 3, 30)\n  Scene.SetExposure(2)\nend\n"
                                  "function E:Update(dt) self.contagem = self.object.particleCount end\nreturn E\n"; }
      Scene sc; ScriptServices sv; std::vector<std::string> errors; sv.onError = [&errors](const std::string& m) { errors.push_back(m); std::cout << m << "\n"; };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
      GameObject& o = sc.CreateGameObject("Efeito"); o.SetPrimitive(MeshSource::Cube()); o.SetScript(path);
      scripts.Start();
      CHECK(errors.empty() && o.HasParticles() && o.GetParticles().GetCount() == 7);
      CHECK(o.GetMaterial().GetSurface().alphaMode == AlphaMode::Blend && o.GetMaterial().GetSurface().opacity == 0.5f && o.GetMaterial().GetSurface().emissionColor.x == 1.0f);
      CHECK(sc.GetFog().enabled && sc.GetFog().start == 3.0f && sc.GetPostProcess().exposure == 2.0f);
      fs::remove_all(dir);
    }
    std::cout << "23 visual " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 24. fim da fase 6: terreno, juntas, veiculo, save, pausa, interface navegavel, tela de carregamento, cascatas
    const int before = fails;
    namespace fs = std::filesystem;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    { // terreno: alturas, normal, malha, colisao e arquivo
      Terrain t; t.resolution = 33; t.size = 32; t.maxHeight = 10; t.Flatten(0.5f);
      CHECK(std::fabs(t.HeightAt(3, -7) - 5.0f) < 1e-4f && t.NormalAt(0, 0).y > 0.999f);
      t.ApplyBrush(Terrain::Brush::Raise, 0, 0, 4, 10, 0.5f);           // sobe o meio
      CHECK(t.HeightAt(0, 0) > 5.4f && std::fabs(t.HeightAt(12, 12) - 5.0f) < 1e-4f);
      t.GenerateHills(7, 0.5f);
      float lo = 1, hi = 0; for (float h : t.heights) { lo = std::min(lo, h); hi = std::max(hi, h); }
      CHECK(lo < 0.05f && hi > 0.95f);
      const std::string code = t.EncodeHeights(); Terrain u = t; u.heights.clear();
      CHECK(u.DecodeHeights(code) && std::fabs(u.HeightAt(5.3f, -2.1f) - t.HeightAt(5.3f, -2.1f)) < 0.001f);
      Mesh m; t.BuildMesh(m); CHECK(m.GetVertexCount() == 33u * 33u && m.GetIndexCount() == 32u * 32u * 6u);
      // a malha bate com HeightAt (mesmos triangulos)
      bool igual = true; for (const auto& v : m.GetVertices()) igual = igual && std::fabs(t.HeightAt(v.position.x, v.position.z) - v.position.y) < 1e-3f;
      CHECK(igual);
      Scene s;
      GameObject& chao = s.CreateGameObject("Terreno"); Terrain& tt = chao.AddTerrain(33, 32, 6); tt.GenerateHills(3, 0.4f); chao.RebuildTerrainMesh();
      chao.GetTransform().SetPosition({ 2, -1, 0 });
      float y = 0; CHECK(chao.GetTerrainHeight(4, 1, y) && std::fabs(y - (tt.HeightAt(2, 1) - 1)) < 1e-4f);
      CHECK(!chao.GetTerrainHeight(40, 0, y));
      GameObject& bola = s.CreateGameObject("Bola"); bola.SetSphereCollider(0.5f); bola.SetBodyType(BodyType::Dynamic); bola.GetTransform().SetPosition({ 4, 12, 1 });
      Run(s, 3);
      float chaoY = 0; chao.GetTerrainHeight(bola.GetWorldPosition().x, bola.GetWorldPosition().z, chaoY);
      std::cout << "24 bola no terreno: y=" << bola.GetWorldPosition().y << " chao=" << chaoY << "\n";
      CHECK(bola.GetWorldPosition().y > chaoY - 0.1f && bola.GetWorldPosition().y < chaoY + 1.2f);   // nao atravessou
      Scene r; CHECK(SceneSerializer::LoadSceneFromString(r, SceneSerializer::SaveSceneToString(s), na, "terreno"));
      GameObject* lido = r.FindGameObject("Terreno");
      CHECK(lido && lido->HasTerrain() && lido->GetTerrain().resolution == 33 && lido->HasMesh() &&
            std::fabs(lido->GetTerrain().HeightAt(2, 1) - tt.HeightAt(2, 1)) < 0.001f && lido->GetCollider().shape == ColliderShape::Mesh);
    }
#ifdef VERTEX_USE_JOLT
    { // juntas: porta na dobradica, pendulo na corda, mola e motor
      Scene s;
      GameObject& chao = s.CreateGameObject("Chao"); chao.SetBoxCollider({ 20, 0.5f, 20 }, { 0, -0.5f, 0 });
      GameObject& porta = s.CreateGameObject("Porta"); porta.SetBoxCollider({ 0.5f, 1, 0.05f }); porta.SetBodyType(BodyType::Dynamic); porta.GetTransform().SetPosition({ 0, 1.1f, 0 });
      JointSettings dobradica; dobradica.type = JointType::Hinge; dobradica.anchor = { -0.5f, 0, 0 }; dobradica.axis = { 0, 1, 0 };
      dobradica.limits = true; dobradica.minLimit = -90; dobradica.maxLimit = 90; porta.SetJoint(dobradica);
      GameObject& bola = s.CreateGameObject("Pendulo"); bola.SetSphereCollider(0.2f); bola.SetBodyType(BodyType::Dynamic); bola.GetTransform().SetPosition({ 5, 3, 0 });
      JointSettings corda; corda.type = JointType::Distance; corda.targetAnchor = { 3, 3, 0 }; bola.SetJoint(corda); // presa no ponto (3,3,0) do mundo
      GameObject& roda = s.CreateGameObject("Roda"); roda.SetCylinderCollider(0.5f, 0.1f); roda.SetBodyType(BodyType::Dynamic); roda.GetTransform().SetPosition({ -5, 3, 0 });
      roda.GetBody().gravityScale = 0;
      JointSettings eixo; eixo.type = JointType::Hinge; eixo.axis = { 0, 1, 0 }; eixo.motor = true; eixo.motorSpeed = 180; roda.SetJoint(eixo);
      porta.GetBody().velocity = Vector3(0, 0, 2);   // empurrao na porta
      Run(s, 1.0f);
      const Vector3 p = porta.GetWorldPosition();
      std::cout << "24 porta x=" << p.x << " z=" << p.z << ", pendulo y=" << bola.GetWorldPosition().y
                << ", giro da roda " << roda.GetBody().angularVelocity.y << " rad/s\n";
      CHECK(std::fabs((p - Vector3(-0.5f, 1.1f, 0)).Length() - 0.5f) < 0.06f && std::fabs(p.z) > 0.05f);  // girou em volta da dobradica
      CHECK((bola.GetWorldPosition() - Vector3(3, 3, 0)).Length() < 2.05f && bola.GetWorldPosition().y < 2.5f); // caiu, preso pela corda
      CHECK(std::fabs(roda.GetBody().angularVelocity.y - 3.14159f) < 0.3f);                                   // motor a 180 graus/s
      // arquivo
      Scene r; CHECK(SceneSerializer::LoadSceneFromString(r, SceneSerializer::SaveSceneToString(s), na, "juntas"));
      CHECK(r.FindGameObject("Porta") && r.FindGameObject("Porta")->HasJoint() && r.FindGameObject("Porta")->GetJoint().limits &&
            r.FindGameObject("Roda")->GetJoint().motor && r.FindGameObject("Pendulo")->GetJoint().type == JointType::Distance);
      // soltar a junta: a porta sai da dobradica
      porta.RemoveJoint(); porta.GetBody().velocity = Vector3(3, 0, 0); Run(s, 0.5f);
      CHECK((porta.GetWorldPosition() - Vector3(-0.5f, porta.GetWorldPosition().y, 0)).Length() > 0.8f);
    }
    { // veiculo: acelera, vira e freia; as rodas visuais acompanham
      Scene s;
      GameObject& chao = s.CreateGameObject("Chao"); chao.SetBoxCollider({ 200, 0.5f, 200 }, { 0, -0.5f, 0 });
      GameObject& carro = s.CreateGameObject("Carro"); carro.SetBoxCollider({ 0.9f, 0.4f, 2 }); carro.SetBodyType(BodyType::Dynamic);
      carro.GetBody().mass = 1200; carro.GetTransform().SetPosition({ 0, 1.2f, 0 });
      VehicleSettings v; v.wheelObjects = { "RodaFE", "RodaFD", "RodaTE", "RodaTD" }; carro.SetVehicle(v);
      for (const char* nome : { "RodaFE", "RodaFD", "RodaTE", "RodaTD" }) { GameObject& w = s.CreateGameObject(nome); w.SetPrimitive(MeshSource::Cylinder()); w.GetTransform().SetScale({ 0.4f, 0.15f, 0.4f }); }
      Run(s, 1.0f);   // assenta na suspensao
      const float alturaParado = carro.GetWorldPosition().y;
      carro.GetVehicle().throttle = 1; Run(s, 3.0f);
      const float velocidade = carro.GetVehicle().speed; const Vector3 andou = carro.GetWorldPosition();
      carro.GetVehicle().steering = 1; Run(s, 1.5f);
      const Vector3 virou = carro.GetWorldPosition();
      carro.GetVehicle().throttle = 0; carro.GetVehicle().steering = 0; carro.GetVehicle().brake = 1; Run(s, 4.0f);
      std::cout << "24 carro: parado y=" << alturaParado << ", " << velocidade << " km/h em 3 s, z=" << andou.z
                << ", virou para x=" << virou.x << ", freou para " << carro.GetVehicle().speed << " km/h\n";
      CHECK(alturaParado > 0.4f && alturaParado < 1.2f);
      CHECK(velocidade > 15.0f && andou.z > 5.0f);
      CHECK(std::fabs(virou.x - andou.x) > 0.5f);
      CHECK(std::fabs(carro.GetVehicle().speed) < 2.0f);
      GameObject* roda = s.FindGameObject("RodaTE");
      CHECK(roda && (roda->GetWorldPosition() - carro.GetWorldPosition()).Length() < 2.5f && roda->GetWorldPosition().y < carro.GetWorldPosition().y);
      Scene r; CHECK(SceneSerializer::LoadSceneFromString(r, SceneSerializer::SaveSceneToString(s), na, "carro"));
      CHECK(r.FindGameObject("Carro") && r.FindGameObject("Carro")->HasVehicle() && r.FindGameObject("Carro")->GetVehicle().wheelObjects.size() == 4);
    }
#endif
    { // cilindro, cascatas e loadingImage no arquivo
      Scene s; GameObject& c = s.CreateGameObject("Barril"); c.SetPrimitive(MeshSource::Cylinder(24));
      CHECK(c.GetMesh()->GetVertexCount() == 2u * 25u + 2u * 26u);
      Vector3 lo, hi; c.GetMesh()->GetBounds(lo, hi); CHECK(std::fabs(hi.y - 1) < 1e-5f && std::fabs(lo.x + 1) < 0.01f);
      s.GetShadows().cascades = true; s.GetShadows().distance = 120;
      Scene r; CHECK(SceneSerializer::LoadSceneFromString(r, SceneSerializer::SaveSceneToString(s), na, "cilindro"));
      CHECK(r.FindGameObject("Barril") && r.FindGameObject("Barril")->GetMeshSource().kind == MeshSource::Kind::Cylinder && r.GetShadows().cascades && r.GetShadows().distance == 120.0f);
      GameManifest gm; gm.loadingImage = "Assets/carregando.png"; GameManifest gm2; std::string err;
      CHECK(gm2.LoadFromJson(gm.ToJson(), err) && gm2.loadingImage == "Assets/carregando.png");
    }
    { // tela de carregamento: le os arquivos da cena numa thread
      AssetCache cache; ScenePreloader pre;
      CHECK(pre.Start("Assets/Scenes/visual.vscene", cache));
      const int total = pre.GetTotal();
      int espera = 0; while (!pre.IsDone() && espera < 5000) { SDL_Delay(5); espera += 5; }
      CHECK(pre.IsDone() && pre.GetProgress() == 1.0f);
      pre.Finish(cache);
      std::cout << "24 carregamento em segundo plano: " << total << " arquivos\n";
      CHECK(total >= 5 && cache.HasModel("Assets/Models/boneco.glb") && cache.HasTexture("Assets/Textures/ceu_tarde.png"));
      ScenePreloader de_novo; CHECK(de_novo.Start("Assets/Scenes/visual.vscene", cache) && de_novo.GetTotal() == 0); // ja na memoria
      while (!de_novo.IsDone()) SDL_Delay(1);
      de_novo.Finish(cache);
      CHECK(!pre.Start("Assets/Scenes/nao_existe.vscene", cache));
    }
    { // interface navegavel: teclado e controle mudam o foco e os valores
      Input input; UIWidgets ui;
      auto key = [&input](SDL_Scancode code) { SDL_Event e{}; e.type = SDL_EVENT_KEY_DOWN; e.key.scancode = code; e.key.down = true; input.ProcessEvent(e);
                                               SDL_Event u{}; u.type = SDL_EVENT_KEY_UP; u.key.scancode = code; u.key.down = false; input.ProcessEvent(u); };
      float volume = 0.5f; bool cheia = false; int qualidade = 0; int clicou = -1;
      const std::vector<std::string> opcoes = { "Baixa", "Media", "Alta" };
      auto frame = [&]() {
        ui.BeginFrame(&input, -100, -100);
        if (ui.Button("Jogar", 0, 0, 100, 40)) clicou = 0;
        ui.Slider("Volume", volume, 0, 1, 0, 50, 100, 40);
        ui.Toggle("Tela cheia", cheia, 0, 100, 100, 40);
        ui.Select("Qualidade", qualidade, opcoes, 0, 150, 100, 40);
        if (ui.Button("Sair", 0, 200, 100, 40)) clicou = 4;
        input.BeginFrame(); };
      frame(); frame();
      key(SDL_SCANCODE_RETURN); frame(); CHECK(clicou == 0 && ui.IsNavigating());        // Enter no primeiro
      key(SDL_SCANCODE_DOWN); frame(); key(SDL_SCANCODE_RIGHT); frame(); key(SDL_SCANCODE_RIGHT); frame();
      CHECK(ui.GetFocusIndex() == 1 && std::fabs(volume - 0.6f) < 1e-4f);                // slider +5% duas vezes
      key(SDL_SCANCODE_DOWN); frame(); key(SDL_SCANCODE_SPACE); frame(); CHECK(cheia);  // marcar
      key(SDL_SCANCODE_DOWN); frame(); key(SDL_SCANCODE_LEFT); frame(); CHECK(qualidade == 2); // volta e da a volta
      key(SDL_SCANCODE_UP); frame(); key(SDL_SCANCODE_UP); frame(); key(SDL_SCANCODE_UP); frame(); key(SDL_SCANCODE_UP); frame(); // do primeiro volta para o ultimo
      key(SDL_SCANCODE_RETURN); frame(); CHECK(clicou == 4);
      key(SDL_SCANCODE_ESCAPE); ui.BeginFrame(&input, -100, -100); CHECK(ui.BackPressed()); input.BeginFrame();
    }
    { // save game, pausa e tela de fim de jogo pelo Lua
      const fs::path dir = fs::temp_directory_path() / "vertex_teste_save";
      fs::remove_all(dir);
      const std::string path = (dir / "S.lua").string();
      fs::create_directories(dir);
      { std::ofstream f(path); f << "local S = {}\nfunction S:Start()\n"
          "  Save.Set('moedas', 7) Save.Set('nome', 'Ana') Save.Set('pos', Vec3(1, 2, 3)) Save.Set('itens', { 'espada', 'chave' }) Save.Set('opc', { som = 0.5, ok = true })\n"
          "  assert(Save.Write('slot1'))\n  Save.Clear()\n  assert(Save.Get('moedas', 0) == 0)\n  assert(Save.Read('slot1'))\n"
          "  local p = Save.Get('pos') assert(p.y == 2 and Save.Get('moedas') == 7 and Save.Get('itens')[2] == 'chave' and Save.Get('opc').ok)\n"
          "  assert(Save.WriteTable('recorde', { pontos = 42 })) assert(Save.ReadTable('recorde').pontos == 42) assert(Save.ReadTable('nada') == nil)\n"
          "  assert(Save.Exists('slot1')) local lista = Save.List() assert(#lista == 2)\n"
          "  assert(Save.Delete('slot1') and not Save.Exists('slot1'))\n"
          "  assert(not pcall(Save.Set, 'f', function() end))\n"
          "  assert(not pcall(Save.Write, '../fora'))\n"
          "  Game.SetPaused(true)\nend\nreturn S\n"; }
      Scene sc; ScriptServices sv; std::vector<std::string> errors; sv.onError = [&errors](const std::string& m) { errors.push_back(m); std::cout << m << "\n"; };
      sv.saveFolder = [dir]() { return (dir / "saves").string(); };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
      GameObject& o = sc.CreateGameObject("O"); o.SetScript(path);
      scripts.Start();
      CHECK(errors.empty() && scripts.GetTimeScale() == 0.0f && fs::exists(dir / "saves" / "recorde.vsave"));
      std::string err;
      CHECK(scripts.RunString("Game.SetPaused(false) Time.SetScale(0.5) assert(Time.GetScale() == 0.5 and not Game.IsPaused())", "tempo", err));
      scripts.Update(0.1f);
      CHECK(scripts.RunString("assert(math.abs(Time.dt - 0.05) < 1e-6 and math.abs(Time.unscaledDt - 0.1) < 1e-6)", "dt", err));
      if (!err.empty()) std::cout << err << "\n";
      scripts.Shutdown();
      fs::remove_all(dir);
    }
    { // plataforma: perder a ultima vida mostra o fim de jogo (pausado) e "Tentar de novo" recarrega
      Scene sc; Input input; std::string loaded; float mx = 0, my = 0;
      const fs::path dir = fs::temp_directory_path() / "vertex_teste_gameover"; fs::remove_all(dir);
      ScriptServices sv; sv.input = &input; sv.loadScene = [&loaded](const std::string& p) { loaded = p; };
      sv.viewSize = [](float& w, float& h) { w = 1280; h = 720; }; sv.mousePosition = [&](float& x, float& y) { x = mx; y = my; };
      sv.saveFolder = [dir]() { return dir.string(); };
      std::vector<std::string> errors; sv.onError = [&errors](const std::string& m) { errors.push_back(m); std::cout << m << "\n"; };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
      CHECK(SceneSerializer::LoadScene(sc, "Assets/Scenes/plataforma.vscene", na));
      scripts.Start();
      auto frames = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f * scripts.GetTimeScale()); input.BeginFrame(); } };
      frames(10);
      std::string err;
      CHECK(scripts.RunString("Game.data.moedas = 3 local j = Scene.Find('Jogador').script j.vidasRestantes = 1 j:Renascer()", "fim", err));
      frames(2);
      CHECK(scripts.GetTimeScale() == 0.0f && scripts.RunString("assert(Scene.Find('GameOver').script.visivel)", "visivel", err));
      // Enter no primeiro botao ("Tentar de novo")
      SDL_Event e{}; e.type = SDL_EVENT_KEY_DOWN; e.key.scancode = SDL_SCANCODE_RETURN; e.key.down = true; input.ProcessEvent(e);
      frames(1);
      CHECK(loaded == "Assets/Scenes/plataforma.vscene" && scripts.GetTimeScale() == 1.0f);
      CHECK(fs::exists(dir / "recorde.vsave"));   // recorde de 3 moedas guardado
      // pausa: P pausa, Enter em "Continuar" volta
      SDL_Event up{}; up.type = SDL_EVENT_KEY_UP; up.key.scancode = SDL_SCANCODE_RETURN; up.key.down = false; input.ProcessEvent(up); frames(1);
      CHECK(scripts.RunString("Scene.Find('GameOver').script.visivel = false", "esconde", err));
      SDL_Event p{}; p.type = SDL_EVENT_KEY_DOWN; p.key.scancode = SDL_SCANCODE_P; p.key.down = true; input.ProcessEvent(p); frames(1);
      CHECK(scripts.GetTimeScale() == 0.0f && scripts.RunString("assert(Scene.Find('Pausa').script.pausado)", "pausou", err));
      SDL_Event pu{}; pu.type = SDL_EVENT_KEY_UP; pu.key.scancode = SDL_SCANCODE_P; pu.key.down = false; input.ProcessEvent(pu); frames(1);
      SDL_Event ret{}; ret.type = SDL_EVENT_KEY_DOWN; ret.key.scancode = SDL_SCANCODE_RETURN; ret.key.down = true; input.ProcessEvent(ret); frames(1);
      CHECK(scripts.GetTimeScale() == 1.0f);
      CHECK(errors.empty());
      scripts.Shutdown();
      fs::remove_all(dir);
    }
    std::cout << "24 fim da fase 6 " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 25. editor de cenario: pinceis novos, formato do pincel, buracos, camadas pintadas
    const int before = fails;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    auto make = [](float flat) { Terrain t; t.resolution = 65; t.size = 64; t.maxHeight = 10; t.Flatten(flat); return t; };
    { // peso do pincel: borda dura/suave, quadrado, giro e mascara
      Terrain::BrushSettings b; b.radius = 10; b.falloff = 0;
      CHECK(Terrain::BrushWeight(0, 0, b) == 1.0f && Terrain::BrushWeight(9.9f, 0, b) == 1.0f && Terrain::BrushWeight(10.1f, 0, b) == 0.0f);
      b.falloff = 1; CHECK(Terrain::BrushWeight(5, 0, b) > 0.3f && Terrain::BrushWeight(5, 0, b) < 0.7f && Terrain::BrushWeight(9.5f, 0, b) < 0.05f);
      b.falloff = 0; CHECK(Terrain::BrushWeight(8, 8, b) == 0.0f);   // canto: fora do circulo
      b.square = true; CHECK(Terrain::BrushWeight(8, 8, b) == 1.0f);  // dentro do quadrado
      b.rotation = 45; CHECK(Terrain::BrushWeight(8, 8, b) == 0.0f && Terrain::BrushWeight(0, 13.5f, b) == 1.0f); // girado vira losango
      Terrain::BrushMask mask; std::vector<unsigned char> img(4 * 4 * 4, 255);
      for (int y = 0; y < 4; ++y) for (int x = 0; x < 2; ++x) { unsigned char* px = &img[(y * 4 + x) * 4]; px[0] = px[1] = px[2] = 0; }  // metade esquerda preta
      mask.FromImage(img.data(), 4, 4);
      Terrain::BrushSettings m; m.radius = 10; m.falloff = 0; m.mask = &mask;
      CHECK(mask.IsValid() && Terrain::BrushWeight(-8, 0, m) < 0.01f && Terrain::BrushWeight(8, 0, m) > 0.99f);
    }
    { // ruido: muda so dentro do pincel; repetir aprofunda
      Terrain t = make(0.5f); Terrain::BrushSettings b; b.radius = 12; b.strength = 6; b.noiseScale = 3;
      t.ApplyBrush(Terrain::Brush::Noise, 0, 0, b, 0.5f);
      float lo = 1e9f, hi = -1e9f; for (int i = 0; i < 20; ++i) { float h = t.HeightAt(-6 + i * 0.6f, 2); lo = std::min(lo, h); hi = std::max(hi, h); }
      CHECK(hi - lo > 0.3f && std::fabs(t.HeightAt(25, 25) - 5.0f) < 1e-4f);
    }
    { // tercos: rampa lisa vira degraus de 1 m
      Terrain t = make(0.0f);
      for (int z = 0; z < t.resolution; ++z) for (int x = 0; x < t.resolution; ++x) t.heights[z * t.resolution + x] = x / 64.0f * 0.8f;
      Terrain::BrushSettings b; b.radius = 40; b.strength = 40; b.falloff = 0; b.terraceStep = 1.0f;
      for (int i = 0; i < 30; ++i) t.ApplyBrush(Terrain::Brush::Terrace, 0, 0, b, 0.05f);
      int perto = 0; for (int x = 2; x < 60; ++x) { const float h = t.Sample(x, 32) * 10.0f; if (std::fabs(h - std::round(h)) < 0.12f) ++perto; }
      CHECK(perto > 45);   // quase todos os pontos num degrau inteiro
    }
    { // erosao: pico afiado fica menos inclinado e a terra se conserva
      Terrain t = make(0.1f); t.heights[32 * 65 + 32] = 0.9f;
      float soma = 0; for (float h : t.heights) soma += h;
      Terrain::BrushSettings b; b.radius = 6; b.strength = 10;
      for (int i = 0; i < 60; ++i) t.ApplyBrush(Terrain::Brush::Erode, 0, 0, b, 0.05f);
      float soma2 = 0; for (float h : t.heights) soma2 += h;
      CHECK(t.Sample(32, 32) < 0.5f && std::fabs(soma2 - soma) / soma < 0.03f);
    }
    { // rampa: reta entre dois pontos, sem mexer longe
      Terrain t = make(0.2f);
      t.ApplyRamp(Vector3(-20, 1, 0), Vector3(20, 9, 0), 4, 0.5f);
      CHECK(std::fabs(t.HeightAt(0, 0) - 5.0f) < 0.15f && std::fabs(t.HeightAt(-20, 0) - 1.0f) < 0.15f && std::fabs(t.HeightAt(10, 0) - 7.0f) < 0.15f);
      CHECK(std::fabs(t.HeightAt(0, 15) - 2.0f) < 1e-4f);
    }
    { // buraco: tira triangulos; Ctrl tapa; arquivo
      Terrain t = make(0.3f); Mesh antes; t.BuildMesh(antes);
      Terrain::BrushSettings b; b.radius = 4;
      t.ApplyBrush(Terrain::Brush::Hole, 0, 0, b, 0.1f);
      Mesh depois; t.BuildMesh(depois);
      CHECK(t.IsHole(0.2f, 0.2f) && !t.IsHole(20, 20) && t.HasHoles() && depois.GetIndexCount() < antes.GetIndexCount());
      const std::string code = t.EncodeHoles(); Terrain u = make(0.3f);
      CHECK(!code.empty() && u.DecodeHoles(code) && u.holes == t.holes);
      t.Resize(129); CHECK(t.holes.size() == 128u * 128u && t.IsHole(0.2f, 0.2f));
      b.invert = true; b.radius = 8; t.ApplyBrush(Terrain::Brush::Hole, 0, 0, b, 0.1f);
      CHECK(!t.HasHoles() && t.EncodeHoles().empty());
    }
    { // camadas: pintar, apagar, pesos somam 255, tirar camada, pintura automatica, arquivo
      Terrain t = make(0.2f);
      CHECK(t.AddLayer("grama.png") == 0 && t.AddLayer("pedra.png") == 1 && t.AddLayer("areia.png") == 2);
      CHECK(t.splat.size() == 65u * 65u * Terrain::MaxLayers && t.DominantLayer(0, 0) == 0);
      const unsigned int versao = t.splatVersion;
      Terrain::BrushSettings b; b.radius = 6; b.strength = 20; b.paintLayer = 1;
      for (int i = 0; i < 10; ++i) t.ApplyBrush(Terrain::Brush::Paint, 0, 0, b, 0.1f);
      CHECK(t.DominantLayer(0, 0) == 1 && t.DominantLayer(20, 20) == 0 && t.splatVersion != versao);
      bool soma = true; for (size_t i = 0; i < t.splat.size(); i += Terrain::MaxLayers) { int total = 0; for (int c = 0; c < Terrain::MaxLayers; ++c) total += t.splat[i + c]; soma = soma && total == 255 && t.splat[i + 3] == 0; }
      CHECK(soma);
      float w[Terrain::MaxLayers]; t.LayerWeights(0, 0, w); CHECK(w[1] > 0.9f && w[3] == 0.0f);
      b.invert = true; for (int i = 0; i < 10; ++i) t.ApplyBrush(Terrain::Brush::Paint, 0, 0, b, 0.1f);
      CHECK(t.DominantLayer(0, 0) == 0);
      b.invert = false; b.paintLayer = 2; for (int i = 0; i < 10; ++i) t.ApplyBrush(Terrain::Brush::Paint, 10, 0, b, 0.1f);
      t.RemoveLayer(0);   // grama sai: areia vira a camada 1 (indice 1)
      CHECK(t.layers.size() == 2u && t.layers[1].texture == "areia.png" && t.DominantLayer(10, 0) == 1);
      // pintura automatica: pedra na encosta, areia embaixo
      Terrain a = make(0.0f); a.maxHeight = 20; a.AddLayer("grama"); a.AddLayer("pedra"); a.AddLayer("areia");   // encosta de 35 graus
      for (int z = 0; z < 65; ++z) for (int x = 0; x < 65; ++x) a.heights[z * 65 + x] = x < 40 ? 0.02f + x * 0.002f : 0.1f + (x - 40) * 0.035f;
      Terrain::AutoPaintRules r; r.baseLayer = 0; r.slopeLayer = 1; r.slopeDegrees = 30; r.lowLayer = 2; r.lowHeight = 1.0f;
      a.AutoPaint(r);
      CHECK(a.DominantLayer(-28, 0) == 2 && a.DominantLayer(0, 0) == 0 && a.DominantLayer(20, 0) == 1);
      // arquivo: camadas, pintura e buracos na cena
      Scene s; GameObject& g = s.CreateGameObject("Terreno"); Terrain& tt = g.AddTerrain(65, 64, 20);
      tt = a; tt.ApplyBrush(Terrain::Brush::Hole, 5, 5, Terrain::BrushSettings{}, 0.1f); tt.layers[1].tint = Vector3(0.5f, 0.6f, 0.7f); tt.layers[2].tiling = 3;
      g.RebuildTerrainMesh();
      const std::string text = SceneSerializer::SaveSceneToString(s);
      Scene s2; CHECK(SceneSerializer::LoadSceneFromString(s2, text, na));
      const GameObject* g2 = s2.FindGameObject("Terreno");
      CHECK(g2 && g2->GetTerrain().layers.size() == 3u && g2->GetTerrain().splat == tt.splat && g2->GetTerrain().holes == tt.holes);
      CHECK(g2 && g2->GetTerrain().layers[1].tint == Vector3(0.5f, 0.6f, 0.7f) && std::fabs(g2->GetTerrain().layers[2].tiling - 3) < 1e-4f && g2->GetTerrain().layers[0].texture == "grama");
      CHECK(g2 && g2->GetTerrainLayerAt(20, 0) == 1 && g2->GetTerrainLayerAt(5.2f, 5.2f) == -1 && g2->GetTerrainLayerAt(90, 0) == -1);
      // Lua: Scene.TerrainLayer
      Input input; ScriptServices sv; sv.input = &input; std::vector<std::string> erros; sv.onError = [&erros](const std::string& m) { erros.push_back(m); };
      ScriptSystem scripts; CHECK(scripts.Initialize(s2, sv));
      std::string err;
      CHECK(scripts.RunString("assert(Scene.TerrainLayer(-28, 0) == 3 and Scene.TerrainLayer(20, 0) == 2 and Scene.TerrainLayer(90, 0) == nil)", "camada", err));
      CHECK(scripts.RunString("assert(Scene.Find('Terreno'):TerrainLayerAt(0, 0) == 1)", "camada_obj", err));
      if (!err.empty()) std::cout << err << "\n";
      scripts.Shutdown();
    }
    std::cout << "25 editor de cenario " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 26. folhagem, agua e pintura com 8 camadas
    const int before = fails;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    auto make = [](float flat) { Terrain t; t.resolution = 65; t.size = 64; t.maxHeight = 10; t.Flatten(flat); return t; };
    { // 8 camadas: pintar a oitava, arquivo com 4 ou 8 canais
      Terrain t = make(0.2f);
      for (int i = 0; i < 8; ++i) CHECK(t.AddLayer("c" + std::to_string(i)) == i);
      CHECK(t.AddLayer("nona") == -1 && t.layers.size() == 8u);
      Terrain::BrushSettings b; b.radius = 6; b.strength = 30; b.paintLayer = 7;
      for (int i = 0; i < 10; ++i) t.ApplyBrush(Terrain::Brush::Paint, 0, 0, b, 0.1f);
      CHECK(t.DominantLayer(0, 0) == 7 && t.DominantLayer(20, 20) == 0);
      float w[Terrain::MaxLayers]; t.LayerWeights(0, 0, w); CHECK(w[7] > 0.9f);
      Terrain u = make(0.2f); for (int i = 0; i < 8; ++i) u.AddLayer("c");
      CHECK(u.DecodeSplat(t.EncodeSplat()) && u.splat == t.splat);
      Terrain q = make(0.2f); q.AddLayer("a"); q.AddLayer("b");   // ate 4: arquivo com 4 canais (abre nas versoes antigas)
      b.paintLayer = 1; q.ApplyBrush(Terrain::Brush::Paint, 0, 0, b, 0.1f);
      Terrain q2 = make(0.2f); q2.AddLayer("a"); q2.AddLayer("b");
      CHECK(q.EncodeSplat().size() < t.EncodeSplat().size() * 2 / 3 && q2.DecodeSplat(q.EncodeSplat()) && q2.splat == q.splat);
      t.RemoveLayer(0); CHECK(t.layers.size() == 7u && t.DominantLayer(0, 0) == 6);
      // arquivo: relevo da camada, mistura pela altura, quebra de repeticao
      Scene sc; GameObject& g = sc.CreateGameObject("T"); Terrain& tt = g.AddTerrain(65, 64, 10); tt = t;
      tt.layers[2].normalMap = "Assets/Textures/n.png"; tt.layers[2].normalStrength = 1.7f; tt.heightBlend = 0.8f; tt.antiTiling = false;
      g.RebuildTerrainMesh();
      Scene sc2; CHECK(SceneSerializer::LoadSceneFromString(sc2, SceneSerializer::SaveSceneToString(sc), na));
      const GameObject* g2 = sc2.FindGameObject("T");
      CHECK(g2 && g2->GetTerrain().layers.size() == 7u && g2->GetTerrain().splat == tt.splat);
      CHECK(g2 && g2->GetTerrain().layers[2].normalMap == "Assets/Textures/n.png" && std::fabs(g2->GetTerrain().layers[2].normalStrength - 1.7f) < 1e-4f);
      CHECK(g2 && std::fabs(g2->GetTerrain().heightBlend - 0.8f) < 1e-4f && !g2->GetTerrain().antiTiling && g2->GetTerrainLayerAt(0, 0) == 6);
    }
    { // folhagem: pincel, densidade, inclinacao, buraco, arrancar, preencher, arquivo
      Terrain t = make(0.2f);
      CHECK(t.foliageTypes.empty() && t.AddFoliageType(Terrain::FoliageShape::Grass) == 0 && t.AddFoliageType(Terrain::FoliageShape::Pine) == 1);
      CHECK(t.foliageTypes[0].name == "Grama" && !t.foliageTypes[0].castShadows && t.foliageTypes[1].collision);
      t.foliageTypes[0].density = 2.0f;
      const unsigned int v0 = t.foliageVersion;
      int plantadas = 0; for (int i = 0; i < 40; ++i) plantadas += t.PaintFoliage(0, 0, 0, 5, 1.0f, 100 + i);
      const size_t grama = t.FoliageCount(0);
      const float esperado = 2.0f * 3.14159f * 25.0f;   // densidade x area
      CHECK(plantadas == static_cast<int>(grama) && grama > esperado * 0.5f && grama < esperado * 1.1f && t.foliageVersion != v0);
      bool dentro = true; for (const auto& f : t.foliage) dentro = dentro && f.x * f.x + f.z * f.z <= 25.01f && f.scale >= 0.69f && f.scale <= 1.31f;
      CHECK(dentro);
      std::cout << "26 grama: " << grama << " no circulo de 5 m (esperado ~" << static_cast<int>(esperado) << ")\n";
      // espaco minimo: duas do mesmo tipo nao ficam coladas
      float menor = 1e9f; for (size_t i = 0; i < t.foliage.size(); ++i) for (size_t j = i + 1; j < t.foliage.size(); ++j) { const float dx = t.foliage[i].x - t.foliage[j].x, dz = t.foliage[i].z - t.foliage[j].z; menor = std::min(menor, std::sqrt(dx * dx + dz * dz)); }
      CHECK(menor >= 0.7f / std::sqrt(2.0f) - 1e-3f);
      // encosta: so ate a inclinacao maxima
      Terrain e = make(0.0f); e.AddFoliageType(Terrain::FoliageShape::Pine); e.foliageTypes[0].density = 0.5f; e.foliageTypes[0].maxSlope = 30;
      for (int z = 0; z < 65; ++z) for (int x = 0; x < 65; ++x) e.heights[z * 65 + x] = x < 32 ? 0.1f : 0.1f + (x - 32) * 0.15f;   // 0 graus / ~56 graus
      e.FillFoliage(0, -1, 7);
      bool semNaEncosta = true; for (const auto& f : e.foliage) semNaEncosta = semNaEncosta && f.x < 1.5f;
      CHECK(e.FoliageCount(0) > 100 && semNaEncosta);
      // buraco: nao planta
      Terrain h = make(0.2f); h.AddFoliageType(Terrain::FoliageShape::Rock); h.foliageTypes[0].density = 1.0f;
      Terrain::BrushSettings hb; hb.radius = 6; hb.falloff = 0; h.ApplyBrush(Terrain::Brush::Hole, 0, 0, hb, 0.1f);
      h.FillFoliage(0, -1, 3); bool foraDoBuraco = true; for (const auto& f : h.foliage) foraDoBuraco = foraDoBuraco && !h.IsHole(f.x, f.z);
      CHECK(h.FoliageCount(0) > 1000 && foraDoBuraco);
      // arrancar e preencher so numa camada
      CHECK(t.EraseFoliage(0, 0, 0, 2) > 0 && t.FoliageCount(0) < grama);
      t.AddLayer("grama"); t.AddLayer("areia"); Terrain::BrushSettings pb; pb.radius = 12; pb.falloff = 0; pb.strength = 50; pb.paintLayer = 1;
      for (int i = 0; i < 10; ++i) t.ApplyBrush(Terrain::Brush::Paint, 15, 15, pb, 0.1f);
      t.foliageTypes[1].density = 0.2f; CHECK(t.FillFoliage(1, 1, 9) > 10);
      bool soNaAreia = true; for (const auto& f : t.foliage) if (f.type == 1) soNaAreia = soNaAreia && (f.x - 15) * (f.x - 15) + (f.z - 15) * (f.z - 15) < 14.0f * 14.0f;
      CHECK(soNaAreia);
      // arquivo da folhagem
      Terrain c = make(0.2f); c.foliageTypes = t.foliageTypes;
      CHECK(c.DecodeFoliage(t.EncodeFoliage()) && c.foliage.size() == t.foliage.size());
      bool igual = true; for (size_t i = 0; i < c.foliage.size(); ++i) igual = igual && c.foliage[i].x == t.foliage[i].x && c.foliage[i].z == t.foliage[i].z && c.foliage[i].type == t.foliage[i].type && std::fabs(c.foliage[i].scale - t.foliage[i].scale) < 0.001f;
      CHECK(igual);
      // tirar um tipo renumera os outros
      const size_t pinheiros = t.FoliageCount(1); t.RemoveFoliageType(0);
      CHECK(t.foliageTypes.size() == 1u && t.FoliageCount(0) == pinheiros && t.FoliageCount(-1) == pinheiros);
      // cena: tipos e plantas no arquivo
      Scene sc; GameObject& g = sc.CreateGameObject("Mato"); Terrain& tt = g.AddTerrain(65, 64, 10); tt = t; tt.foliageTypes[0].tint = Vector3(0.5f, 0.9f, 0.4f); tt.foliageTypes[0].wind = false;
      g.RebuildTerrainMesh();
      Scene sc2; CHECK(SceneSerializer::LoadSceneFromString(sc2, SceneSerializer::SaveSceneToString(sc), na));
      const GameObject* g2 = sc2.FindGameObject("Mato");
      CHECK(g2 && g2->GetTerrain().foliageTypes.size() == 1u && g2->GetTerrain().foliage.size() == tt.foliage.size());
      CHECK(g2 && g2->GetTerrain().foliageTypes[0].shape == Terrain::FoliageShape::Pine && g2->GetTerrain().foliageTypes[0].tint == Vector3(0.5f, 0.9f, 0.4f) && !g2->GetTerrain().foliageTypes[0].wind);
      // malhas prontas
      for (int shape = 0; shape < 6; ++shape) { float altura = 0; Mesh m = BuildFoliageMesh(static_cast<Terrain::FoliageShape>(shape), altura); CHECK(m.GetIndexCount() > 30 && altura > 0.3f); }
    }
    { // troncos solidos (fisica Jolt): o raio bate no pinheiro
      Scene s; GameObject& chao = s.CreateGameObject("Chao"); Terrain& t = chao.AddTerrain(65, 64, 10); t.Flatten(0.0f); chao.RebuildTerrainMesh();
      const int pine = t.AddFoliageType(Terrain::FoliageShape::Pine);
      Terrain::FoliageInstance arvore; arvore.x = 0; arvore.z = -10; arvore.scale = 1.0f; arvore.type = static_cast<std::uint8_t>(pine);
      t.foliage.push_back(arvore); t.TouchFoliage();
      Run(s, 0.1f);
      RaycastHit hit;
      const bool bateu = s.Raycast({0, 1, 0}, {0, 0, -1}, 30, hit);
      if (std::string(PhysicsWorld::GetBackendName()) == "Jolt Physics")
      {
        CHECK(bateu && std::fabs(hit.distance - (10.0f - t.foliageTypes[0].collisionRadius)) < 0.1f);
        t.foliage.clear(); t.TouchFoliage(); Run(s, 0.05f);
        CHECK(!s.Raycast({0, 1, 0}, {0, 0, -1}, 30, hit));
      }
      else
      {
        CHECK(!bateu);   // fisica simples: troncos so com a Jolt (avisado no README)
      }
    }
    { // agua: componente, malha, ondas, altura, arquivo e Lua
      Scene s; GameObject& lago = s.CreateGameObject("Lago");
      Water& w = lago.AddWater(20.0f);
      lago.GetTransform().SetPosition(Vector3(5, 1.5f, 0));
      CHECK(lago.HasWater() && lago.GetMeshSource().kind == MeshSource::Kind::Water && lago.GetMesh()->GetVertexCount() > 400 && !lago.HasCollider());
      CHECK(lago.GetMaterial().GetSurface().IsTransparent() && !lago.GetCastShadows());
      float y = 0; CHECK(lago.GetWaterHeight(10, 5, y) && std::fabs(y - 1.5f) < 1e-4f && !lago.GetWaterHeight(20, 0, y));
      float maior = 0; for (int i = 0; i < 200; ++i) maior = std::max(maior, std::fabs(w.WaveOffset(i * 0.37f, i * 0.91f, i * 0.1f)));
      CHECK(maior > 0.02f && maior <= w.waveHeight + 1e-4f);
      w.clarity = 6; w.waveHeight = 0.3f; w.shallowColor = Vector3(0.2f, 0.7f, 0.6f); w.foam = 0.2f;
      Scene s2; CHECK(SceneSerializer::LoadSceneFromString(s2, SceneSerializer::SaveSceneToString(s), na));
      const GameObject* l2 = s2.FindGameObject("Lago");
      CHECK(l2 && l2->HasWater() && std::fabs(l2->GetWater().clarity - 6) < 1e-4f && std::fabs(l2->GetWater().waveHeight - 0.3f) < 1e-4f && std::fabs(l2->GetWater().foam - 0.2f) < 1e-4f);
      CHECK(l2 && l2->GetWater().shallowColor == Vector3(0.2f, 0.7f, 0.6f) && l2->HasMesh() && l2->GetMaterial().GetSurface().IsTransparent());
      Input input; ScriptServices sv; sv.input = &input; std::vector<std::string> erros; sv.onError = [&erros](const std::string& m) { erros.push_back(m); };
      ScriptSystem scripts; CHECK(scripts.Initialize(s2, sv));
      std::string err;
      CHECK(scripts.RunString("assert(math.abs(Scene.WaterHeight(10, 5) - 1.5) < 0.001 and Scene.WaterHeight(40, 0) == nil)", "agua", err));
      if (!err.empty()) std::cout << err << "\n";
      scripts.Shutdown();
    }
    std::cout << "26 folhagem, agua e 8 camadas " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 27. Vertex Editor: paleta, comandos e atalhos, arranjos, ferramentas, avisos, validacao, preferencias
    const int before = fails;
    using namespace VertexEditor;
    namespace fs = std::filesystem;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    { // cores e paleta da marca
      VxColor c; CHECK(VxColor::FromHex("#0A0F14", c) && c.r == 0x0A && c.g == 0x0F && c.b == 0x14 && c.a == 255 && c.ToHex() == "#0A0F14");
      CHECK(VxColor::FromHex("00b8ffcc", c) && c.b == 0xFF && c.a == 0xCC && c.ToHex() == "#00B8FFCC");
      CHECK(!VxColor::FromHex("#12345", c) && !VxColor::FromHex("#GG0000", c) && !VxColor::FromHex("", c));
      const VxPalette p = VxPalette::Default();
      CHECK(p.background.ToHex() == "#0A0F14" && p.panel.ToHex() == "#111821" && p.panelAlt.ToHex() == "#1A2330");
      CHECK(p.accent.ToHex() == "#00B8FF" && p.selection.ToHex() == "#0080FF" && p.text.ToHex() == "#E5EDF5" && !p.light);
      CHECK(VxPalette::Presets().size() >= 3 && VxPalette::FindPreset("Vertex Claro") && VxPalette::FindPreset("Vertex Claro")->light && !VxPalette::FindPreset("nao existe"));
      VxPalette q = VxPalette::Default();
      CHECK(q.FromPairs({ { "accent", "#FF0000" }, { "papel_errado", "#00FF00" }, { "text", "verde" } }) == 1 && q.accent.ToHex() == "#FF0000" && q.text == p.text);
      VxPalette r; r.FromPairs(q.ToPairs()); CHECK(r.accent == q.accent && r.background == q.background && r.error == q.error);
      { const VxColor black{ 0, 0, 0, 255 }, other{ 200, 100, 50, 255 }, half{ 100, 50, 25, 255 }; CHECK(black.Mix(other, 0.5f) == half); }
    }
    { // atalhos: ler e escrever
      VxShortcut k;
      CHECK(VxShortcut::Parse("Ctrl+Shift+S", k) && k.ctrl && k.shift && !k.alt && k.key == "S" && k.ToString() == "Ctrl+Shift+S");
      CHECK(VxShortcut::Parse("ctrl+s", k) && k.ctrl && k.key == "S");
      CHECK(VxShortcut::Parse("F5", k) && !k.ctrl && k.key == "F5" && VxShortcut::Parse("del", k) && k.key == "Delete");
      CHECK(VxShortcut::Parse("Ctrl+,", k) && k.key == "Comma" && k.ToString() == "Ctrl+," && VxShortcut::Parse(k.ToString(), k) && k.key == "Comma");
      CHECK(VxShortcut::Parse("Alt+2", k) && k.alt && k.key == "2" && VxShortcut::Parse("Shift+]", k) && k.shift && k.key == "]");
      CHECK(!VxShortcut::Parse("Ctrl+Foo", k) && !VxShortcut::Parse("Hyper+S", k) && VxShortcut::Parse("", k) && k.IsEmpty());
    }
    { // comandos: executar, habilitado, trocar atalho, conflito, salvar e aplicar
      VxCommandRegistry reg; int saves = 0, opens = 0; bool canOpen = false;
      VxCommand a; a.id = "file.save"; a.label = "Salvar"; a.menu = "Arquivo"; VxShortcut::Parse("Ctrl+S", a.defaultShortcut); a.action = [&saves]() { ++saves; };
      VxCommand b; b.id = "file.open"; b.label = "Abrir"; b.menu = "Arquivo"; VxShortcut::Parse("Ctrl+O", b.defaultShortcut); b.action = [&opens]() { ++opens; }; b.enabled = [&canOpen]() { return canOpen; };
      VxCommand c; c.id = "help.about"; c.label = "Sobre"; c.menu = "Ajuda"; c.action = []() {};
      reg.Register(a); reg.Register(b); reg.Register(c);
      CHECK(reg.Execute("file.save") && saves == 1 && !reg.Execute("file.open") && opens == 0 && !reg.Execute("nao.existe"));
      canOpen = true; CHECK(reg.Execute("file.open") && opens == 1);
      CHECK(reg.Menus() == std::vector<std::string>({ "Arquivo", "Ajuda" }) && reg.InMenu("Arquivo").size() == 2u && reg.Conflicts().empty());
      VxShortcut ctrlS; VxShortcut::Parse("Ctrl+S", ctrlS);
      CHECK(reg.FindByShortcut(ctrlS) && reg.FindByShortcut(ctrlS)->id == "file.save");
      std::string displaced; CHECK(reg.SetShortcut("file.open", ctrlS, &displaced) && displaced == "file.save");   // tira o atalho de quem tinha
      CHECK(reg.Find("file.save")->shortcut.IsEmpty() && reg.FindByShortcut(ctrlS)->id == "file.open" && reg.Conflicts().empty());
      VxShortcut bad; bad.key = "Tecla"; CHECK(!reg.SetShortcut("file.open", bad));
      const auto custom = reg.CustomShortcuts();
      CHECK(custom.size() == 2u);
      VxCommandRegistry reg2; reg2.Register(a);   // file.open ainda nao existe aqui
      CHECK(reg2.ApplyCustomShortcuts(custom) == 1 && reg2.Find("file.save")->shortcut.IsEmpty());
      reg2.Register(b); CHECK(reg2.Find("file.open")->shortcut == ctrlS);   // aplicado ao registrar
      CHECK(reg2.CustomShortcuts().size() == 2u);
      reg.ResetAllShortcuts(); CHECK(reg.Find("file.save")->shortcut == ctrlS && reg.CustomShortcuts().empty());
      reg.ResetShortcut("file.open"); CHECK(reg.Find("file.open")->shortcut.ToString() == "Ctrl+O");
      CHECK(reg.Remove("help.about") && !reg.Find("help.about") && !reg.Remove("help.about"));
    }
    { // arranjos salvos com nome
      const fs::path dir = fs::temp_directory_path() / "vertex_arranjos_teste";
      fs::remove_all(dir);
      VxLayoutStore store; store.SetFolder(dir.string());
      CHECK(VxLayoutStore::SanitizeName("  Meu arranjo!/../x ") == "Meu arranjox" && VxLayoutStore::SanitizeName("Ação 2") == "Ação 2");
      CHECK(store.Save("Terreno", "[Window][A]\nPos=1,2\n") && store.Save("Scripts", "[Window][B]\n") && !store.Save("../", "x"));
      std::string text; CHECK(store.Load("Terreno", text) && text == "[Window][A]\nPos=1,2\n" && store.Exists("Scripts"));
      CHECK(store.List() == std::vector<std::string>({ "Scripts", "Terreno" }));
      CHECK(store.Remove("Scripts") && !store.Exists("Scripts") && store.List().size() == 1u && !store.Load("Scripts", text));
      fs::remove_all(dir);
    }
    { // ferramentas (modulos)
      struct Dummy : VxTool
      {
        const char* name; bool allowed = true; bool valid = true; int on = 0, off = 0;
        explicit Dummy(const char* n) : name(n) {}
        const char* Id() const override { return name; }
        const char* Name() const override { return name; }
        bool CanActivate() const override { return allowed; }
        void OnActivate() override { ++on; }
        void OnDeactivate() override { ++off; }
        bool StillValid() const override { return valid; }
        void RegisterCommands(VxCommandRegistry& r) override { VxCommand c; c.id = std::string("tools.") + name; c.action = []() {}; r.Register(c); }
      };
      VxCommandRegistry reg; VxToolRegistry tools;
      Dummy* t1 = static_cast<Dummy*>(tools.Register(std::make_unique<Dummy>("terreno"), &reg));
      Dummy* t2 = static_cast<Dummy*>(tools.Register(std::make_unique<Dummy>("folhagem"), &reg));
      CHECK(t1 && t2 && !tools.Register(std::make_unique<Dummy>("terreno")) && reg.Find("tools.terreno") && reg.Find("tools.folhagem"));
      CHECK(tools.Activate("terreno") && tools.IsActive("terreno") && t1->on == 1);
      CHECK(tools.Activate("folhagem") && t1->off == 1 && t2->on == 1 && tools.Active() == t2);
      t1->allowed = false; CHECK(!tools.Activate("terreno") && tools.Active() == t2 && !tools.Activate("nada"));
      t2->valid = false; tools.Validate(); CHECK(!tools.Active() && t2->off == 1);
    }
    { // avisos
      VxNotificationQueue q; q.Push("Cena salva", VxNotifyKind::Success, 2.0f); q.Push("Cena salva", VxNotifyKind::Success, 2.0f);
      CHECK(q.Items().size() == 1u && q.Items()[0].count == 2);
      q.Push("Erro", VxNotifyKind::Error, 1.0f); CHECK(q.Items().size() == 2u);
      q.Update(1.5f); CHECK(q.Items().size() == 1u && q.Items()[0].text == "Cena salva");
      q.Update(1.0f); CHECK(q.Items().empty());
      for (int i = 0; i < 9; ++i) q.Push("aviso " + std::to_string(i)); CHECK(q.Items().size() == q.MaxVisible && q.Items().back().text == "aviso 8");
      VxNotification n; n.duration = 4.0f; n.age = 0.0f; CHECK(n.Opacity() == 0.0f); n.age = 2.0f; CHECK(n.Opacity() == 1.0f);
    }
    { // validacao dos campos
      CHECK(VxValidate::Float(std::nanf(""), 0.0f, 10.0f, 3.0f) == 3.0f && VxValidate::Float(INFINITY, 0.0f, 0.0f, 1.0f) == 1.0f);
      CHECK(VxValidate::Float(25.0f, 0.0f, 10.0f, 0.0f) == 10.0f && VxValidate::Float(-5.0f, 0.0f, 0.0f, 0.0f) == -5.0f);
      CHECK(VxValidate::Int(50, 1, 10) == 10 && VxValidate::Int(-3, 0, 0) == -3);
      CHECK(VxValidate::Name("  Carro\n  ") == "Carro" && VxValidate::Name("Árvore", 2) == "\xC3\x81");   // nao corta no meio do Á
    }
    { // tipos do navegador de conteudo
      CHECK(VertexAssetBrowser::Classify("a/b.GLB", false) == VxAssetType::Model && VertexAssetBrowser::Classify("x.png", false) == VxAssetType::Texture);
      CHECK(VertexAssetBrowser::Classify("m.vmat", false) == VxAssetType::Material && VertexAssetBrowser::Classify("s.vscene", false) == VxAssetType::Scene);
      CHECK(VertexAssetBrowser::Classify("j.lua", false) == VxAssetType::Script && VertexAssetBrowser::Classify("p", true) == VxAssetType::Folder);
      CHECK(VertexAssetBrowser::PassesFilter(VxAssetType::Model, 0) && VertexAssetBrowser::PassesFilter(VxAssetType::Folder, 2) &&
            VertexAssetBrowser::PassesFilter(VxAssetType::Texture, 2) && !VertexAssetBrowser::PassesFilter(VxAssetType::Model, 2));
      CHECK(std::string(VertexAssetBrowser::FilterName(3)) == "Materiais" && VertexAssetBrowser::FilterCount() == 9);
    }
    { // preferencias: tema, paleta, atalhos, janela, paineis (e a versao antiga com lightTheme)
      const fs::path dir = fs::temp_directory_path() / "vertex_prefs_teste"; fs::create_directories(dir);
      EditorSettings a; a.theme = "Grafite"; a.paletteOverrides = { { "accent", "#FF00AA" } }; a.shortcuts = { { "file.save", "Ctrl+Alt+S" }, { "edit.delete", "" } };
      a.windowX = 10; a.windowY = 20; a.windowWidth = 1280; a.windowHeight = 720; a.windowMaximized = true; a.panels = { { "Console", false }, { "Hierarchy", true } };
      a.wireframe = true; a.lastLayout = "Terreno"; a.assetFilter = 2;
      CHECK(a.Save((dir / "editor.json").string()));
      EditorSettings b; CHECK(b.Load((dir / "editor.json").string()));
      CHECK(b.theme == "Grafite" && b.paletteOverrides == a.paletteOverrides && b.shortcuts.size() == 2u && b.windowWidth == 1280 && b.windowMaximized);
      CHECK(b.panels.size() == 2u && b.wireframe && b.lastLayout == "Terreno" && b.assetFilter == 2);
      { std::ofstream old(dir / "old.json"); old << "{\"lightTheme\": true, \"accentColor\": 2}"; }
      EditorSettings c; CHECK(c.Load((dir / "old.json").string()) && c.theme == "Vertex Claro");
      fs::remove_all(dir);
    }
    { // material em arquivo, ordem dos objetos, objeto travado
      Scene s; GameObject& g = s.CreateGameObject("Caixa"); g.SetPrimitive(MeshSource::Cube());
      g.GetMaterial().SetBaseColor(Vector3(0.8f, 0.2f, 0.1f)); g.GetMaterial().SetRoughness(0.25f); g.GetMaterial().GetSurface().opacity = 0.5f;
      g.GetMaterial().GetSurface().alphaMode = AlphaMode::Blend;
      const std::string mat = SceneSerializer::SaveMaterialToString(g.GetMaterial());
      GameObject& h = s.CreateGameObject("Outra"); h.SetPrimitive(MeshSource::Sphere());
      CHECK(mat.find("vertex-material") != std::string::npos && SceneSerializer::LoadMaterialFromString(h, mat, na));
      CHECK(h.GetMaterial().GetBaseColor() == Vector3(0.8f, 0.2f, 0.1f) && std::fabs(h.GetMaterial().GetRoughness() - 0.25f) < 1e-4f &&
            h.GetMaterial().GetSurface().alphaMode == AlphaMode::Blend && std::fabs(h.GetMaterial().GetSurface().opacity - 0.5f) < 1e-4f);
      CHECK(!SceneSerializer::LoadMaterialFromString(h, "{\"format\":\"vertex-scene\"}", na) && !SceneSerializer::LoadMaterialFromString(h, "nao e json", na));
      GameObject& k = s.CreateGameObject("Terceira");
      CHECK(s.IndexOf(&k) == 2 && s.MoveGameObject(&k, 0) && s.GetGameObject(0) == &k && s.GetGameObject(1) == &g && s.IndexOf(&h) == 2);
      g.SetLocked(true);
      Scene s2; CHECK(SceneSerializer::LoadSceneFromString(s2, SceneSerializer::SaveSceneToString(s), na));
      CHECK(s2.GetGameObject(0) && std::string(s2.GetGameObject(0)->GetName()) == "Terceira" && s2.FindGameObject("Caixa")->IsLocked() && !s2.FindGameObject("Outra")->IsLocked());
      // clique na cena ignora o travado (acerta o que esta atras)
      Scene c; GameObject& frente = c.CreateGameObject("Frente"); frente.SetPrimitive(MeshSource::Cube()); frente.GetTransform().position = Vector3(0, 0, 2);
      GameObject& tras = c.CreateGameObject("Tras"); tras.SetPrimitive(MeshSource::Cube()); tras.GetTransform().position = Vector3(0, 0, -2);
      EditorPicking::Hit hit; CHECK(EditorPicking::Pick(c, { 0, 0, 10 }, { 0, 0, -1 }, hit) && hit.object == &frente);
      frente.SetLocked(true); CHECK(EditorPicking::Pick(c, { 0, 0, 10 }, { 0, 0, -1 }, hit) && hit.object == &tras && EditorPicking::LockedInHierarchy(frente));
    }
    std::cout << "27 Vertex Editor (camada propria) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 28. Editor de Material: documento (desfazer, salvo/sujo, descartar), ligacao objeto <-> .vmat
    const int before = fails;
    using namespace VertexEditor;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    { // CopyFrom copia tudo; o arquivo .vmat nao guarda a propria ligacao
      Material a; a.SetBaseColor(Vector3(0.1f, 0.5f, 0.9f)); a.SetMetallic(1.0f); a.SetRoughness(0.2f); a.SetTextureSource("Assets/Textures/x.png");
      a.GetSurface().emissionColor = Vector3(1, 0.3f, 0); a.GetSurface().tilingU = 3.0f; a.SetAssetSource("Assets/M_A.vmat");
      Material b; b.CopyFrom(a);
      CHECK(b.GetBaseColor() == a.GetBaseColor() && b.GetMetallic() == 1.0f && b.GetTextureSource() == "Assets/Textures/x.png" &&
            b.GetSurface().emissionColor == Vector3(1, 0.3f, 0) && b.GetSurface().tilingU == 3.0f && b.GetAssetSource() == "Assets/M_A.vmat");
      CHECK(SceneSerializer::SaveMaterialToString(a).find("\"asset\"") == std::string::npos);
      Material moved(std::move(b)); CHECK(moved.GetAssetSource() == "Assets/M_A.vmat");
      // Carregar volta ao padrao o que o arquivo nao tem e nao liga ao arquivo
      Material plain; plain.SetBaseColor(Vector3(0.3f, 0.3f, 0.3f));
      CHECK(SceneSerializer::LoadMaterialInto(a, SceneSerializer::SaveMaterialToString(plain), na));
      CHECK(a.GetBaseColor() == Vector3(0.3f, 0.3f, 0.3f) && a.GetTextureSource().empty() && a.GetSurface().emissionColor == Vector3(0, 0, 0) &&
            a.GetSurface().tilingU == 1.0f && a.GetAssetSource().empty());
      CHECK(!SceneSerializer::LoadMaterialInto(a, "{}", na) && !SceneSerializer::LoadMaterialInto(a, "lixo", na));
    }
    { // documento: abrir, sujo, desfazer/refazer, descartar, salvar
      Material base; base.SetBaseColor(Vector3(0.8f, 0.8f, 0.8f)); base.SetRoughness(0.6f);
      const std::string text = MaterialDocument::Serialize(base);
      Material work; MaterialDocument doc;
      CHECK(!doc.IsOpen() && !doc.Open("", text, work, na) && !doc.Open("Assets/M_X.vmat", "nao e json", work, na) && !doc.IsOpen());
      CHECK(doc.Open("Assets/Materials/M_Pedra.vmat", text, work, na) && doc.IsOpen() && doc.Name() == "M_Pedra" && !doc.IsDirty(work));
      CHECK(work.GetBaseColor() == Vector3(0.8f, 0.8f, 0.8f) && !doc.CanUndo());
      doc.BeginEdit(work, "Cor"); CHECK(!doc.CommitEdit(work) && !doc.CanUndo());   // clicou sem mudar
      doc.BeginEdit(work, "Cor"); work.SetBaseColor(Vector3(1, 0, 0)); CHECK(doc.CommitEdit(work) && doc.CanUndo() && doc.UndoLabel() == "Cor" && doc.IsDirty(work));
      doc.BeginEdit(work, "Rugosidade"); work.SetRoughness(0.1f); CHECK(doc.CommitEdit(work));
      CHECK(doc.Undo(work, na) && std::fabs(work.GetRoughness() - 0.6f) < 1e-4f && work.GetBaseColor() == Vector3(1, 0, 0) && doc.CanRedo() && doc.RedoLabel() == "Rugosidade");
      CHECK(doc.Redo(work, na) && std::fabs(work.GetRoughness() - 0.1f) < 1e-4f && !doc.CanRedo());
      CHECK(doc.Undo(work, na) && doc.Undo(work, na) && work.GetBaseColor() == Vector3(0.8f, 0.8f, 0.8f) && !doc.IsDirty(work) && !doc.Undo(work, na));
      CHECK(doc.Redo(work, na) && doc.IsDirty(work));
      doc.BeginEdit(work, "Brilho"); work.GetSurface().emissionColor = Vector3(0, 1, 0); CHECK(doc.CommitEdit(work) && !doc.CanRedo());   // nova mudanca limpa o refazer
      CHECK(doc.Revert(work, na) && !doc.IsDirty(work) && work.GetBaseColor() == Vector3(0.8f, 0.8f, 0.8f) && doc.UndoLabel() == "Descartar mudanças");
      CHECK(!doc.Revert(work, na));   // nada para descartar
      CHECK(doc.Undo(work, na) && work.GetSurface().emissionColor == Vector3(0, 1, 0));   // descartar tambem desfaz
      doc.MarkSaved(work); CHECK(!doc.IsDirty(work) && doc.SavedText() == MaterialDocument::Serialize(work));
      for (int i = 0; i < 130; ++i) { doc.BeginEdit(work, "Metal"); work.SetMetallic((i % 2) ? 1.0f : 0.0f); doc.CommitEdit(work); }
      int undos = 0; while (doc.Undo(work, na)) ++undos; CHECK(undos == static_cast<int>(MaterialDocument::MaxUndo));
      doc.SetPath("Assets/M_Renomeado.vmat"); CHECK(doc.Name() == "M_Renomeado");
      doc.Close(); CHECK(!doc.IsOpen() && !doc.CanUndo() && !doc.IsDirty(work));
    }
    { // objetos ligados: contar, sincronizar (cada um com seu shader), renomear, salvar/carregar cena
      Scene s;
      GameObject& a = s.CreateGameObject("A"); a.SetPrimitive(MeshSource::Cube());
      GameObject& b = s.CreateGameObject("B"); b.SetPrimitive(MeshSource::Sphere());
      GameObject& c = s.CreateGameObject("C"); c.SetPrimitive(MeshSource::Plane());
      a.GetMaterial().SetAssetSource("Assets/M_Ouro.vmat"); b.GetMaterial().SetAssetSource("Assets/M_Ouro.vmat");
      Shader* fakeShader = reinterpret_cast<Shader*>(static_cast<std::uintptr_t>(0x10));
      b.GetMaterial().SetShader(fakeShader);
      Material ouro; ouro.SetBaseColor(Vector3(1.0f, 0.8f, 0.2f)); ouro.SetMetallic(1.0f); ouro.SetAssetSource("outro.vmat");
      CHECK(CountMaterialUsers(s, "Assets/M_Ouro.vmat") == 2 && CountMaterialUsers(s, "") == 0 && CountMaterialUsers(s, "Assets/Nada.vmat") == 0);
      CHECK(SyncMaterialUsers(s, "Assets/M_Ouro.vmat", ouro) == 2);
      CHECK(a.GetMaterial().GetBaseColor() == Vector3(1.0f, 0.8f, 0.2f) && b.GetMaterial().GetMetallic() == 1.0f && c.GetMaterial().GetMetallic() == 0.0f);
      CHECK(b.GetMaterial().GetShader() == fakeShader && a.GetMaterial().GetAssetSource() == "Assets/M_Ouro.vmat" && b.GetMaterial().GetAssetSource() == "Assets/M_Ouro.vmat");
      b.GetMaterial().SetShader(nullptr);
      Scene s2; CHECK(SceneSerializer::LoadSceneFromString(s2, SceneSerializer::SaveSceneToString(s), na));
      CHECK(s2.FindGameObject("A")->GetMaterial().GetAssetSource() == "Assets/M_Ouro.vmat" && s2.FindGameObject("C")->GetMaterial().GetAssetSource().empty());
      CHECK(s2.FindGameObject("B")->GetMaterial().GetBaseColor() == Vector3(1.0f, 0.8f, 0.2f));   // a cena guarda a copia dos valores
      CHECK(RelinkMaterialUsers(s, "Assets/M_Ouro.vmat", "Assets/Metais/M_Ouro.vmat") == 2 && CountMaterialUsers(s, "Assets/Metais/M_Ouro.vmat") == 2);
      CHECK(RelinkMaterialUsers(s, "", "x") == 0 && RelinkMaterialUsers(s, "a", "a") == 0);
      // cena antiga (sem "asset") continua abrindo
      Scene s3; CHECK(SceneSerializer::LoadSceneFromString(s3, "{\"format\":\"vertex-scene\",\"version\":1,\"objects\":[{\"id\":1,\"name\":\"X\",\"mesh\":{\"primitive\":\"cube\"},\"material\":{\"color\":[1,0,0]}}]}", na));
      CHECK(s3.FindGameObject("X") && s3.FindGameObject("X")->GetMaterial().GetAssetSource().empty());
    }
    std::cout << "28 Editor de Material " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 29. Gameplay Composer: mecanicas em Lua (Interagivel, Porta com chave, Coletavel, Inventario, Area de gatilho, Ligar/Desligar), eventos e conexoes
    const int before = fails;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    Scene sc; Input input; ScriptServices sv; sv.input = &input;
    int scriptErrors = 0; std::string lastError;
    sv.onError = [&](const std::string& m) { ++scriptErrors; lastError = m; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    // biblioteca: todas abrem e descrevem eventos, acoes e parametros em ordem
    const char* library[] = { "Interagivel", "Porta", "Coletavel", "Inventario", "AreaGatilho", "LigarDesligar" };
    for (const char* name : library) {
      MechanicInfo info; std::string err;
      const bool ok = scripts.GetMechanicInfo(std::string("Assets/Mechanics/") + name + ".lua", info, err);
      CHECK(ok && !info.name.empty() && !info.events.empty() && !info.actions.empty() && !info.params.empty());
      if (!ok) std::cout << err << "\n";
    }
    { MechanicInfo porta; std::string err;
      CHECK(scripts.GetMechanicInfo("Assets/Mechanics/Porta.lua", porta, err) && porta.name == "Porta" && porta.category == "Interação" &&
            porta.params[0].name == "movimento" && porta.params[0].options.size() == 3u && porta.params[2].value.index() == 3 &&
            std::find(porta.actions.begin(), porta.actions.end(), "Destrancar") != porta.actions.end() &&
            std::find(porta.events.begin(), porta.events.end(), "Abriu") != porta.events.end());
      CHECK(!scripts.GetMechanicInfo("Assets/Scripts/Moeda.lua", porta, err) && !err.empty());   // script comum nao e mecanica
    }
    // cena: jogador com inventario, chave, porta trancada (Interagivel + Porta) ligada a uma lampada; area que desliga a lampada
    GameObject& jogador = sc.CreateGameObject("Heroi");
    jogador.GetMechanics().push_back(Mechanic::Make("Inventário", "Assets/Mechanics/Inventario.lua"));
    jogador.GetMechanics()[0].params["itensIniciais"] = std::string("Moeda:2, Mapa");
    GameObject& chave = sc.CreateGameObject("Chave"); chave.GetTransform().position = Vector3(5, 0, 0);
    chave.GetMechanics().push_back(Mechanic::Make("Coletável", "Assets/Mechanics/Coletavel.lua"));
    chave.GetMechanics()[0].params["item"] = std::string("Chave Vermelha"); chave.GetMechanics()[0].params["categoria"] = std::string("Chave");
    chave.GetMechanics()[0].params["flutuar"] = 0.0f;
    GameObject& porta = sc.CreateGameObject("Porta"); porta.GetTransform().position = Vector3(10, 0, 0);
    porta.GetMechanics().push_back(Mechanic::Make("Interagível", "Assets/Mechanics/Interagivel.lua"));
    porta.GetMechanics().push_back(Mechanic::Make("Porta", "Assets/Mechanics/Porta.lua"));
    porta.GetMechanics()[1].params["trancada"] = true; porta.GetMechanics()[1].params["chave"] = std::string("Chave Vermelha");
    porta.GetMechanics()[1].params["gastarChave"] = true; porta.GetMechanics()[1].params["tempo"] = 0.25f;
    porta.GetMechanics()[1].connections.push_back({ "Abriu", "Lampada", "Ligar/Desligar", "Ligar", "" });
    porta.GetMechanics()[1].connections.push_back({ "Abriu", "Heroi", "Inventário", "Adicionar", "Trofeu:1" });
    GameObject& lampada = sc.CreateGameObject("Lampada"); lampada.GetTransform().position = Vector3(0, 30, 0);
    lampada.GetMechanics().push_back(Mechanic::Make("Ligar/Desligar", "Assets/Mechanics/LigarDesligar.lua"));
    lampada.GetMechanics()[0].params["modo"] = std::string("objeto inteiro"); lampada.GetMechanics()[0].params["comecaLigado"] = false;
    GameObject& zona = sc.CreateGameObject("Zona"); zona.GetTransform().position = Vector3(-10, 0, 0);
    zona.GetMechanics().push_back(Mechanic::Make("Área de gatilho", "Assets/Mechanics/AreaGatilho.lua"));
    zona.GetMechanics()[0].connections.push_back({ "Entrou", "Lampada", "", "Desligar", "" });
    GameObject& desligada = sc.CreateGameObject("Desligada");   // mecanica desligada no inspetor nao roda
    desligada.GetMechanics().push_back(Mechanic::Make("Coletável", "Assets/Mechanics/Coletavel.lua"));
    desligada.GetMechanics()[0].enabled = false;
    // arquivo: ida e volta igual
    { Scene copy; CHECK(SceneSerializer::LoadSceneFromString(copy, SceneSerializer::SaveSceneToString(sc), na));
      const GameObject* p2 = copy.FindGameObject("Porta");
      CHECK(p2 && p2->GetMechanics().size() == 2u && p2->GetMechanics()[1].type == "Porta" && p2->GetMechanics()[1].connections == porta.GetMechanics()[1].connections &&
            std::get<bool>(p2->GetMechanics()[1].params.at("trancada")) && std::get<std::string>(p2->GetMechanics()[1].params.at("chave")) == "Chave Vermelha");
      CHECK(copy.FindGameObject("Desligada")->GetMechanics()[0].enabled == false && copy.FindGameObject("Zona")->FindMechanic("Área de gatilho"));
      CHECK(SceneSerializer::SaveSceneToString(copy) == SceneSerializer::SaveSceneToString(sc)); }

    auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
    auto frames = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); input.BeginFrame(); } };
    auto pressE = [&]() { key(SDL_SCANCODE_E, true); frames(1); key(SDL_SCANCODE_E, false); frames(1); };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << err << "\n"; return ok; };

    scripts.Start(); frames(2);
    CHECK(!lampada.IsActive() && desligada.IsActive());   // Ligar/Desligar comeca desligado
    CHECK(lua("local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); assert(inv and inv:Count('Moeda') == 2 and inv:Has('Mapa') and not inv:Has('Chave Vermelha'))"));
    // trancada: E perto da porta nao abre e avisa
    jogador.GetTransform().position = Vector3(9, 0, 0); frames(2); pressE(); frames(30);
    CHECK(std::fabs(porta.GetTransform().rotation.y) < 1e-3f && !lampada.IsActive());
    CHECK(lua("assert(Scene.Find('Porta'):GetMechanic('Porta').trancada == true)"));
    // pega a chave
    jogador.GetTransform().position = Vector3(5, 0, 0); frames(2);
    CHECK(!chave.IsActive() && lua("assert(Scene.Find('Heroi'):GetMechanic('Inventário'):Has('Chave Vermelha'))"));
    CHECK(lua("assert(Scene.Find('Heroi'):GetMechanic('Inventário').itens['Chave Vermelha'].categoria == 'Chave')"));
    // volta com a chave: abre, gasta a chave, a conexao liga a lampada e da o trofeu
    jogador.GetTransform().position = Vector3(9, 0, 0); frames(2); pressE(); frames(40);
    CHECK(std::fabs(porta.GetTransform().rotation.y - (90.0f * 3.14159265f / 180.0f)) < 1e-3f);
    CHECK(lampada.IsActive() && lua("local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); assert(not inv:Has('Chave Vermelha') and inv:Count('Trofeu') == 1)"));
    CHECK(porta.GetBody().type == BodyType::Kinematic);
    // E de novo fecha
    pressE(); frames(40);
    CHECK(std::fabs(porta.GetTransform().rotation.y) < 1e-3f);
    // acoes pelo script: Send e GetMechanic
    CHECK(lua("local p = Scene.Find('Porta'); assert(p:HasMechanic('Porta') and not p:HasMechanic('Inventário')); assert(p:Send('Trancar') >= 1); assert(p:GetMechanic('Porta').trancada)"));
    CHECK(lua("Scene.Find('Porta'):Send('Destrancar'); Scene.Find('Porta'):Send('Abrir')")); frames(40);
    CHECK(std::fabs(porta.GetTransform().rotation.y - (90.0f * 3.14159265f / 180.0f)) < 1e-3f);
    // area de gatilho: entrar desliga a lampada (conexao sem mecanica = todas as que tem a acao)
    jogador.GetTransform().position = Vector3(-10, 0, 0); frames(2);
    CHECK(!lampada.IsActive());
    CHECK(lua("assert(Scene.Find('Zona'):GetMechanic('Área de gatilho').dentro ~= nil)"));
    // inventario pelo script e pela acao com texto
    CHECK(lua("local h = Scene.Find('Heroi'); local inv = h:GetMechanic('Inventário'); inv:Add('Poção', 2, 'Consumível'); assert(inv:Remove('Poção', 1) and inv:Count('Poção') == 1); assert(inv:Equip('Mapa') and inv.equipado == 'Mapa'); assert(not inv:Remove('Poção', 5)); h:Send('Adicionar', 'Moeda:3'); assert(inv:Count('Moeda') == 5)"));
    CHECK(desligada.IsActive() && lua("assert(Scene.Find('Desligada'):GetMechanic('Coletável') == nil)"));
    // conexao para objeto que nao existe: avisa uma vez e segue
    const int errorsBefore = scriptErrors;
    porta.GetMechanics()[1].connections.push_back({ "Fechou", "NaoExiste", "", "Ligar", "" });
    CHECK(lua("Scene.Find('Porta'):Send('Fechar')")); frames(30); CHECK(lua("Scene.Find('Porta'):Send('Abrir'); Scene.Find('Porta'):Send('Fechar')"));
    CHECK(scriptErrors == errorsBefore + 1 && lastError.find("NaoExiste") != std::string::npos);
    // conexoes em circulo param (sem travar)
    GameObject& circulo = sc.CreateGameObject("Circulo");
    circulo.GetMechanics().push_back(Mechanic::Make("Ligar/Desligar", "Assets/Mechanics/LigarDesligar.lua"));
    circulo.GetMechanics()[0].params["modo"] = std::string("luz");
    circulo.GetMechanics()[0].connections.push_back({ "Ligou", "", "", "Alternar", "" });
    circulo.GetMechanics()[0].connections.push_back({ "Desligou", "", "", "Alternar", "" });
    frames(1);
    const int errorsLoop = scriptErrors;
    CHECK(lua("Scene.Find('Circulo'):Send('Alternar')"));
    CHECK(scriptErrors == errorsLoop + 1 && lastError.find("circulo") != std::string::npos);
    // script comum e mecanica no mesmo objeto rodam juntos
    GameObject& misto = sc.CreateGameObject("Misto"); misto.SetScript("Assets/Scripts/Moeda.lua");
    misto.GetMechanics().push_back(Mechanic::Make("Inventário", "Assets/Mechanics/Inventario.lua"));
    frames(2);
    CHECK(lua("local m = Scene.Find('Misto'); assert(m.script ~= nil and m:GetMechanic('Inventário') ~= nil)"));
    scripts.Stop();
    CHECK(lua("assert(Scene.Find('Porta'):GetMechanic('Porta') == nil)"));   // parado: nada rodando
    std::cout << "29 Gameplay Composer (mecanicas) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 30. Vida/dano, percepcao, navegacao (engine) e as mecanicas de combate (Inimigo, Causar dano, Barra de vida)
    const int before = fails;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    { // ---- vida e dano ----
      Scene sc;
      GameObject& alvo = sc.CreateGameObject("Alvo");
      GameObject& amigo = sc.CreateGameObject("Amigo");
      GameObject& semVida = sc.CreateGameObject("SemVida");
      HealthSettings h; h.maxHealth = 50; h.invulnerableTime = 0.3f; h.team = 2;
      alvo.AddHealth(h); amigo.AddHealth(h);
      int danos = 0, mortes = 0, curas = 0, revividos = 0; float ultimo = 0;
      const int ouvinte = sc.AddDamageListener([&](const DamageInfo& i) { if (i.revived) ++revividos; else if (i.healed) ++curas; else { ++danos; ultimo = i.amount; } if (i.killed) ++mortes; });
      CHECK(alvo.GetHealthState().current == 50.0f && !alvo.IsDead());
      CHECK(sc.Damage(alvo, 10) == 10.0f && alvo.GetHealthState().current == 40.0f && danos == 1 && ultimo == 10.0f);
      CHECK(sc.Damage(alvo, 10) == 0.0f);                       // invulneravel logo depois do golpe
      sc.Update(0.35f);
      CHECK(sc.Damage(alvo, 5, &amigo) == 0.0f);                // mesmo time nao fere
      CHECK(sc.Damage(alvo, 5, &semVida) == 5.0f);              // fonte sem vida fere
      CHECK(sc.Damage(semVida, 5) == 0.0f && sc.Damage(alvo, -3) == 0.0f && sc.Damage(alvo, std::nanf("")) == 0.0f);
      sc.Update(0.35f);
      CHECK(sc.Heal(alvo, 100) == 15.0f && alvo.GetHealthState().current == 50.0f && curas == 1);
      CHECK(sc.Damage(alvo, 999) == 50.0f && alvo.IsDead() && mortes == 1);   // aplicado = o que tinha
      sc.Update(1.0f);
      CHECK(sc.Damage(alvo, 5) == 0.0f && sc.Heal(alvo, 5) == 0.0f);         // morto: nem dano nem cura
      CHECK(sc.Revive(alvo) && !alvo.IsDead() && alvo.GetHealthState().current == 50.0f && revividos == 1);
      sc.RemoveDamageListener(ouvinte); sc.Damage(amigo, 1); CHECK(danos == 3);
      // regeneracao e sumir ao morrer
      HealthSettings r; r.maxHealth = 10; r.regeneration = 4; r.invulnerableTime = 0; r.destroyOnDeath = true; r.destroyDelay = 0.5f;
      GameObject& regen = sc.CreateGameObject("Regen"); regen.AddHealth(r);
      sc.Damage(regen, 6); sc.Update(0.5f); CHECK(std::fabs(regen.GetHealthState().current - 6.0f) < 1e-3f);
      sc.Update(5.0f); CHECK(regen.GetHealthState().current == 10.0f);
      sc.Damage(regen, 50); CHECK(regen.IsDead()); sc.Update(0.3f); CHECK(sc.FindGameObject("Regen") != nullptr);
      sc.Update(0.3f); CHECK(sc.FindGameObject("Regen") == nullptr);
      // arquivo
      GameObject& ag = sc.CreateGameObject("Agente"); NavAgentSettings a; a.speed = 6; a.rotate = false; ag.AddNavAgent(a);
      sc.GetNavigationSettings().cellSize = 0.25f; sc.GetNavigationSettings().maxStep = 0.6f;
      Scene copy; CHECK(SceneSerializer::LoadSceneFromString(copy, SceneSerializer::SaveSceneToString(sc), na));
      const GameObject* a2 = copy.FindGameObject("Agente"); const GameObject* al2 = copy.FindGameObject("Alvo");
      CHECK(a2 && a2->HasNavAgent() && a2->GetNavAgent().speed == 6.0f && !a2->GetNavAgent().rotate && !a2->HasHealth());
      CHECK(al2 && al2->HasHealth() && al2->GetHealth().maxHealth == 50.0f && al2->GetHealth().team == 2 && al2->GetHealthState().current == 50.0f);
      CHECK(copy.GetNavigationSettings().cellSize == 0.25f && copy.GetNavigationSettings().maxStep == 0.6f);
      CHECK(SceneSerializer::SaveSceneToString(copy) == SceneSerializer::SaveSceneToString(sc));
    }
    // ---- cenario: chao 24x24, parede de x=-12 ate x=6 em z=0, degrau baixo, caixa alta ----
    Scene sc;
    GameObject& chao = sc.CreateGameObject("Chao"); chao.GetTransform().position = Vector3(0, -0.5f, 0); chao.SetBoxCollider(Vector3(12, 0.5f, 12));
    GameObject& parede = sc.CreateGameObject("Parede"); parede.GetTransform().position = Vector3(-3, 1, 0); parede.SetBoxCollider(Vector3(9, 1, 0.2f));
    GameObject& degrau = sc.CreateGameObject("Degrau"); degrau.GetTransform().position = Vector3(9, 0.15f, -8); degrau.SetBoxCollider(Vector3(1.5f, 0.15f, 1.5f));
    GameObject& caixa = sc.CreateGameObject("CaixaAlta"); caixa.GetTransform().position = Vector3(-8, 0.75f, -8); caixa.SetBoxCollider(Vector3(1, 0.75f, 1));
    GameObject& bola = sc.CreateGameObject("BolaSolta"); bola.GetTransform().position = Vector3(8, 0.5f, 8); bola.SetSphereCollider(0.5f); bola.SetBodyType(BodyType::Dynamic);
    { // ---- percepcao ----
      GameObject& olho = sc.CreateGameObject("Olho"); olho.GetTransform().position = Vector3(-6, 1, -5);
      olho.GetTransform().rotation.y = 3.14159265f;                              // frente = +Z; girado 180: olha para -Z
      GameObject& frente = sc.CreateGameObject("Frente"); frente.GetTransform().position = Vector3(-6, 1, -9); frente.SetSphereCollider(0.4f);
      GameObject& tras = sc.CreateGameObject("Tras"); tras.GetTransform().position = Vector3(-6, 1, -2); tras.SetSphereCollider(0.4f);
      GameObject& atrasParede = sc.CreateGameObject("AtrasParede"); atrasParede.GetTransform().position = Vector3(-6, 1, 4); atrasParede.SetSphereCollider(0.4f);
      SightSettings v; v.distance = 20; v.angle = 120; v.eyeHeight = 0;
      float d = 0;
      CHECK(sc.CanSee(olho, frente, v, &d) && std::fabs(d - 4.0f) < 1e-3f);
      CHECK(!sc.CanSee(olho, tras, v));                     // atras (fora do cone)
      SightSettings todo = v; todo.angle = 360; CHECK(sc.CanSee(olho, tras, todo));
      olho.GetTransform().rotation.y = 0.0f;                  // vira para +Z: parede no meio
      CHECK(!sc.CanSee(olho, atrasParede, v) && sc.CanSee(olho, tras, v));
      SightSettings semParede = v; semParede.lineOfSight = false; CHECK(sc.CanSee(olho, atrasParede, semParede));
      SightSettings curta = v; curta.distance = 2; CHECK(!sc.CanSee(olho, tras, curta) && !sc.CanSee(olho, olho, todo));
      sc.DestroyGameObject(&olho); sc.DestroyGameObject(&frente); sc.DestroyGameObject(&tras); sc.DestroyGameObject(&atrasParede);
      sc.Update(0.0f);
    }
    { // ---- navegacao ----
      NavigationSettings& ns = sc.GetNavigationSettings(); ns.cellSize = 0.25f; ns.agentRadius = 0.3f; ns.maxStep = 0.35f;
      CHECK(sc.BuildNavigation());
      const NavigationGrid& nav = sc.GetNavigation();
      std::cout << "    navegacao: " << nav.GetWalkableCount() << " celulas (" << nav.GetWidth() << "x" << nav.GetDepth() << ") em " << nav.GetBuildMilliseconds() << " ms\n";
      CHECK(nav.IsBuilt() && nav.GetWidth() >= 90 && nav.GetWalkableCount() > 5000);
      CHECK(nav.IsWalkable(Vector3(0, 0, -5)) && !nav.IsWalkable(Vector3(-3, 0, 0)) && !nav.IsWalkable(Vector3(-3, 0, 0.35f)));   // parede + raio do agente
      CHECK(nav.IsWalkable(Vector3(8, 0.3f, 8)));                               // bola dinamica nao conta
      float h = 0; CHECK(nav.GroundHeight(Vector3(9, 0, -8), h) && std::fabs(h - 0.3f) < 0.02f);   // em cima do degrau
      std::vector<Vector3> path;
      CHECK(nav.FindPath(Vector3(0, 0, -5), Vector3(0, 0, 5), path) && !path.empty());
      float length = 0; Vector3 at(0, 0, -5); bool contorna = false, todosAndaveis = true;
      for (const Vector3& p : path) { length += (p - at).Length(); at = p; if (p.x > 6.0f) contorna = true; if (!nav.IsWalkable(p)) todosAndaveis = false; }
      CHECK(contorna && todosAndaveis && length > 12.0f && length < 25.0f && (path.back() - Vector3(0, 0, 5)).Length() < 0.3f);
      CHECK(path.size() < 12u);                                                 // caminho esticado (poucos pontos)
      CHECK(nav.FindPath(Vector3(5, 0, -5), Vector3(9, 0.3f, -8), path));        // sobe o degrau baixo
      CHECK(!nav.FindPath(Vector3(0, 0, -5), Vector3(-8, 1.5f, -8), path) || (path.back() - Vector3(-8, 1.5f, -8)).Length() > 0.5f);   // caixa alta: nao sobe
      Vector3 perto; CHECK(nav.ClosestWalkable(Vector3(-3, 0, 0), perto, 3.0f) && nav.IsWalkable(perto));
      CHECK(!nav.FindPath(Vector3(0, 0, -5), Vector3(200, 0, 200), path));       // fora da grade
      // ---- agente sem corpo: contorna a parede e chega ----
      GameObject& guarda = sc.CreateGameObject("Guarda"); guarda.GetTransform().position = Vector3(0, 0.5f, -5);
      guarda.AddNavAgent();
      CHECK(sc.MoveTo(guarda, Vector3(0, 0, 5)) && guarda.GetNavAgentState().moving);
      bool atravessou = false, chegou = false;
      for (int i = 0; i < 60 * 15 && !chegou; ++i) {
        const float zAntes = guarda.GetTransform().position.z;
        sc.Update(1.0f / 60.0f);
        const Vector3 p = guarda.GetTransform().position;
        if ((zAntes < 0 && p.z >= 0) && p.x < 6.0f) atravessou = true;
        if (guarda.GetNavAgentState().arrived) chegou = true;
      }
      CHECK(chegou && !atravessou && (guarda.GetTransform().position - Vector3(0, 0.5f, 5)).Length() < 0.5f && !guarda.GetNavAgentState().moving);
      CHECK(std::fabs(guarda.GetTransform().position.y - 0.5f) < 0.05f);         // colado no chao, mesma altura
      GameObject& semAgente = sc.CreateGameObject("SemAgente"); CHECK(!sc.MoveTo(semAgente, Vector3(0, 0, 0)));
      { // navegacao sobre terreno com morros
        Scene st; GameObject& t = st.CreateGameObject("Terreno"); Terrain& tt = t.AddTerrain(65, 40, 4); tt.GenerateHills(2, 0.3f); t.RebuildTerrainMesh();
        CHECK(st.BuildNavigation() && st.GetNavigation().GetWalkableCount() > 2000);
        std::vector<Vector3> caminho;
        CHECK(st.GetNavigation().FindPath(Vector3(-15, 0, -15), Vector3(15, 0, 15), caminho) && !caminho.empty());
        float hTerreno = 0; CHECK(st.GetNavigation().GroundHeight(Vector3(5, 0, 5), hTerreno) && std::fabs(hTerreno - tt.HeightAt(5, 5)) < 0.3f);
      }
      // ---- agente com corpo Character: anda pela fisica (gravidade, degraus) ----
      GameObject& soldado = sc.CreateGameObject("Soldado"); soldado.GetTransform().position = Vector3(5, 0.9f, -4);
      soldado.SetCapsuleCollider(0.3f, 0.5f); soldado.SetBodyType(BodyType::Character); soldado.AddNavAgent();
      sc.Update(1.0f / 60.0f);
#ifdef VERTEX_USE_JOLT
      const Vector3 destinoSoldado(9, 0.3f, -8);                               // em cima do degrau baixo (a Jolt sobe degraus)
#else
      const Vector3 destinoSoldado(9, 0.0f, -3);                               // fisica simples: Character nao sobe degraus
#endif
      CHECK(sc.MoveTo(soldado, destinoSoldado));
      bool soldadoChegou = false;
      for (int i = 0; i < 60 * 10 && !soldadoChegou; ++i) { sc.Update(1.0f / 60.0f); soldadoChegou = soldado.GetNavAgentState().arrived; }
      const Vector3 sp = soldado.GetWorldPosition();
      CHECK(soldadoChegou && std::fabs(sp.x - destinoSoldado.x) < 0.6f && std::fabs(sp.z - destinoSoldado.z) < 0.6f && sp.y > destinoSoldado.y + 0.6f);
      CHECK(std::fabs(soldado.GetBody().velocity.x) < 1e-4f && std::fabs(soldado.GetBody().velocity.z) < 1e-4f);   // parou
    }
    { // ---- mecanicas: inimigo persegue e ataca, armadilha, barra de vida; eventos pelas conexoes ----
      Input input; ScriptServices sv; sv.input = &input;
      int scriptErrors = 0; sv.onError = [&](const std::string& m) { ++scriptErrors; std::cout << "    erro: " << m << "\n"; };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
      GameObject& heroi = sc.CreateGameObject("Heroi"); heroi.GetTransform().position = Vector3(10, 0.5f, 6);   // visivel pela ponta da parede
      heroi.GetMechanics().push_back(Mechanic::Make("Inventário", "Assets/Mechanics/Inventario.lua"));
      heroi.GetMechanics().push_back(Mechanic::Make("Barra de vida", "Assets/Mechanics/BarraVida.lua"));
      HealthSettings hv; hv.maxHealth = 100; hv.invulnerableTime = 0; heroi.AddHealth(hv);
      GameObject& monstro = sc.CreateGameObject("Monstro"); monstro.GetTransform().position = Vector3(3, 0.5f, -6);
      HealthSettings hm; hm.maxHealth = 30; hm.team = 3; monstro.AddHealth(hm);
      monstro.GetMechanics().push_back(Mechanic::Make("Inimigo", "Assets/Mechanics/Inimigo.lua"));
      monstro.GetMechanics()[0].params["visao"] = 40.0f; monstro.GetMechanics()[0].params["angulo"] = 360.0f;
      monstro.GetMechanics()[0].params["intervalo"] = 0.5f; monstro.GetMechanics()[0].params["velocidadePerseguir"] = 6.0f;
      monstro.GetMechanics()[0].connections.push_back({ "Atacou", "LuzAtaque", "", "Ligar", "" });
      monstro.GetMechanics()[0].connections.push_back({ "Morreu", "LuzMorte", "", "Ligar", "" });
      for (const char* nome : { "LuzAtaque", "LuzMorte" }) {
        GameObject& luz = sc.CreateGameObject(nome); luz.GetTransform().position = Vector3(0, 20, 0);
        luz.GetMechanics().push_back(Mechanic::Make("Ligar/Desligar", "Assets/Mechanics/LigarDesligar.lua"));
        luz.GetMechanics()[0].params["modo"] = std::string("objeto inteiro"); luz.GetMechanics()[0].params["comecaLigado"] = false;
      }
      GameObject& espinhos = sc.CreateGameObject("Espinhos"); espinhos.GetTransform().position = Vector3(-9, 0.2f, 9);
      espinhos.GetMechanics().push_back(Mechanic::Make("Causar dano", "Assets/Mechanics/CausarDano.lua"));
      espinhos.GetMechanics()[0].params["dano"] = 7.0f; espinhos.GetMechanics()[0].params["intervalo"] = 0.0f;
      auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
      scripts.Start(); step(2);
      CHECK(monstro.HasNavAgent());                                              // o Inimigo colocou o agente
      float menor = 1e9f;
      for (int i = 0; i < 60 * 12 && heroi.GetHealthState().current >= 100.0f; ++i) { step(1); menor = std::min(menor, (monstro.GetWorldPosition() - heroi.GetWorldPosition()).Length()); }
      CHECK(heroi.GetHealthState().current < 100.0f && menor < 2.0f);           // contornou a parede, chegou perto e atacou
      step(2); CHECK(sc.FindGameObject("LuzAtaque")->IsActive());               // conexao "Atacou"
      // armadilha: dano so uma vez (intervalo 0) e so em quem tem Vida
      const float antes = heroi.GetHealthState().current;
      heroi.GetTransform().position = Vector3(-9, 0.5f, 9); step(3);
      CHECK(heroi.GetHealthState().current <= antes - 7.0f + 1e-3f);
      const float depois = heroi.GetHealthState().current; heroi.GetTransform().position = Vector3(-9, 0.5f, 9.1f); step(3);
      // (o monstro pode ter batido de novo; a armadilha nao)
      CHECK(heroi.GetHealthState().current >= depois - 10.0f - 1e-3f);
      // API Lua: vida, time, visao, caminho
      std::string err;
      CHECK(scripts.RunString("local m = Scene.Find('Monstro'); assert(m:HasHealth() and m.maxHealth == 30 and m.team == 3 and not m.isDead); m.health = 12; assert(m.health == 12)", "t", err));
      CHECK(scripts.RunString("local p = Navigation.FindPath(Vec3(0,0,-5), Vec3(0,0,5)); assert(p and #p >= 2); assert(Navigation.IsWalkable(Vec3(0,0,-5)) and not Navigation.IsWalkable(Vec3(-3,0,0)))", "t", err));
      CHECK(scripts.RunString("local ok = pcall(function() Scene.Find('Chao'):MoveTo(Vec3(0,0,0)) end); assert(not ok)", "t", err));   // sem agente: erro claro
      CHECK(scripts.RunString("local h = Scene.Find('Heroi'); local ve, d = Scene.Find('Monstro'):CanSee(h, 100, 360, 0.5); assert(type(ve) == 'boolean' and d > 0)", "t", err));
      // matar o monstro: OnDeath, evento Morreu -> conexao
      CHECK(scripts.RunString("local m = Scene.Find('Monstro'); assert(m:Damage(1000, Scene.Find('Heroi')) == 12); assert(m.isDead)", "t", err));
      step(3);
      CHECK(monstro.IsDead() && sc.FindGameObject("LuzMorte")->IsActive() && !monstro.GetNavAgentState().moving);
      CHECK(scripts.RunString("assert(Scene.Find('Monstro'):Revive() and Scene.Find('Monstro').health == 30)", "t", err));
      CHECK(scriptErrors == 0);
      scripts.Stop();
    }
    std::cout << "30 Vida/dano, percepcao, navegacao e combate " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 31. Smart Setup: reconhece animacoes, analisa o modelo, monta Personagem Jogavel e Inimigo, e eles jogam de verdade
    const int before = fails;
    using namespace VertexEditor;
    // nomes de animacao (ingles com prefixo do Mixamo, variacoes e portugues)
    const std::vector<std::string> mixamo = { "Armature|Idle", "Walk_Back", "Walking", "Run", "RunJump", "Jump", "Punch", "Hit_React", "Death" };
    CHECK(MatchClip(mixamo, SmartRole::Idle) == "Armature|Idle" && MatchClip(mixamo, SmartRole::Walk) == "Walking");
    CHECK(MatchClip(mixamo, SmartRole::Run) == "Run" && MatchClip(mixamo, SmartRole::Jump) == "Jump");
    CHECK(MatchClip(mixamo, SmartRole::Attack) == "Punch" && MatchClip(mixamo, SmartRole::Death) == "Death");
    const std::vector<std::string> pt = { "Parado", "Andar", "Correr", "Pular", "Ataque", "Morrer" };
    CHECK(MatchClip(pt, SmartRole::Idle) == "Parado" && MatchClip(pt, SmartRole::Walk) == "Andar" && MatchClip(pt, SmartRole::Run) == "Correr" &&
          MatchClip(pt, SmartRole::Jump) == "Pular" && MatchClip(pt, SmartRole::Attack) == "Ataque" && MatchClip(pt, SmartRole::Death) == "Morrer");
    CHECK(MatchClip({ "Dance", "Wave" }, SmartRole::Walk).empty() && MatchClip({}, SmartRole::Idle).empty());

    Model boneco; CHECK(GltfLoader::Load("Assets/Models/boneco.glb", boneco));
    Scene sc;
    // monta o modelo como o editor (raiz com animador, partes filhas)
    auto spawn = [&](const char* name, const Vector3& at) -> GameObject& {
      GameObject& root = sc.CreateGameObject(name); root.GetTransform().position = at;
      root.SetAnimator(boneco.animation, "Assets/Models/boneco.glb");
      for (size_t i = 0; i < boneco.parts.size(); ++i) {
        GameObject& part = sc.CreateGameObject((std::string(name) + "_parte" + std::to_string(i)).c_str());
        part.SetMesh(boneco.parts[i].mesh, MeshSource::FromModel("Assets/Models/boneco.glb", boneco.parts[i].name, static_cast<int>(i)));
        part.SetParent(&root);
      }
      return root;
    };
    GameObject& chao = sc.CreateGameObject("Chao"); chao.GetTransform().position = Vector3(0, -0.5f, 0); chao.SetBoxCollider(Vector3(30, 0.5f, 30));
    GameObject& modelo = spawn("boneco", Vector3(2, 0, 3));
    const SmartAnalysis a = AnalyzeObject(sc, modelo);
    CHECK(a.valid && a.hasSkeleton && a.clips.size() == 3u && a.animatedName == "boneco" && a.height > 1.0f && a.height < 2.5f);
    CHECK(a.Role(SmartRole::Idle) == "Idle" && a.Role(SmartRole::Walk) == "Walk" && a.Role(SmartRole::Jump) == "Jump" && a.Role(SmartRole::Run).empty() && a.mappedRoles == 3);
    CHECK(!a.suggestions.empty() && a.suggestions.front().profile == SmartProfile::PlayableCharacter && a.Suggests(SmartProfile::Enemy) &&
          a.suggestions.front().score >= 70 && !a.suggestions.front().reasons.empty());
    GameObject& zumbi = sc.CreateGameObject("Zumbi"); zumbi.SetPrimitive(MeshSource::Cube()); zumbi.GetTransform().scale = Vector3(0.3f, 0.9f, 0.3f);
    zumbi.GetTransform().position = Vector3(-6, 0.9f, -6);
    const SmartAnalysis z = AnalyzeObject(sc, zumbi);
    CHECK(z.valid && !z.hasSkeleton && z.suggestions.size() == 2u && z.suggestions.front().profile == SmartProfile::Enemy);   // pelo nome
    GameObject& vazio = sc.CreateGameObject("Vazio"); CHECK(!AnalyzeObject(sc, vazio).valid && AnalyzeObject(sc, vazio).suggestions.empty());

    // ---- Personagem Jogavel ----
    const Vector3 antes = modelo.GetWorldPosition();
    PlayableOptions po = DefaultPlayableOptions(a);
    CHECK(std::fabs(po.capsuleHeight - a.height) < 1e-4f && po.capsuleRadius > 0.1f && po.capsuleRadius < 0.6f && po.roles[1] == "Walk");
    std::vector<std::string> report;
    GameObject* jogador = ApplyPlayableCharacter(sc, modelo, a, po, &report);
    CHECK(jogador && std::string(jogador->GetName()) == "Jogador" && modelo.GetParent() == jogador && report.size() >= 5u);
    CHECK((modelo.GetWorldPosition() - antes).Length() < 1e-3f);                                  // o modelo nao saiu do lugar
    CHECK(jogador->GetBody().type == BodyType::Character && jogador->GetCollider().shape == ColliderShape::Capsule);
    CHECK(std::fabs(jogador->GetTransform().position.y - (a.boundsMin.y + po.capsuleHeight * 0.5f)) < 1e-3f);   // pe no chao do modelo
    CHECK(jogador->HasHealth() && jogador->GetHealth().team == 1 && jogador->FindMechanic("Inventário") && jogador->FindMechanic("Barra de vida"));
    const Mechanic* controle = jogador->FindMechanic("Controle de Personagem");
    CHECK(controle && std::get<std::string>(controle->params.at("animAndar")) == "Walk" && std::get<std::string>(controle->params.at("animCorrer")).empty());
    GameObject* camera = sc.FindGameObject("Câmera do jogador");
    CHECK(camera && camera->FindMechanic("Câmera em terceira pessoa") &&
          std::get<std::string>(camera->FindMechanic("Câmera em terceira pessoa")->params.at("alvo")) == "Jogador");
    CHECK(AnalyzeObject(sc, *jogador).alreadyPlayable && AnalyzeObject(sc, *jogador).suggestions.empty());   // nao oferece de novo
    CHECK(AnalyzeObject(sc, modelo).suggestions.empty());
    CHECK(!modelo.GetLocomotion().enabled);                                         // perna de um osso: sem Movimento automatico

    // ---- Inimigo (outro boneco) ----
    GameObject& outro = spawn("boneco2", Vector3(-6, 0, -8));
    const SmartAnalysis b = AnalyzeObject(sc, outro);
    EnemyOptions eo = DefaultEnemyOptions(b); eo.name = "Guarda"; eo.sight = 40; eo.damage = 10;
    GameObject* guarda = ApplyEnemy(sc, outro, b, eo);
    CHECK(guarda && guarda->HasNavAgent() && guarda->HasHealth() && guarda->GetHealth().team == 2 && guarda->FindMechanic("Inimigo") &&
          outro.GetParent() == guarda && std::get<std::string>(guarda->FindMechanic("Inimigo")->params.at("animAndar")) == "Walk");
    int cameras = 0; for (size_t i = 0; i < sc.GetGameObjectCount(); ++i) if (sc.GetGameObject(i)->FindMechanic("Câmera em terceira pessoa")) ++cameras;
    CHECK(cameras == 1 && UniqueObjectName(sc, "Jogador") == "Jogador 2" && UniqueObjectName(sc, "Novo") == "Novo");
    { // camera antiga (script CameraTerceiraPessoa.lua): e reaproveitada, nao cria uma segunda
      Scene sc2;
      GameObject& camAntiga = sc2.CreateGameObject("CamAntiga"); camAntiga.SetScript("Assets/Scripts/CameraTerceiraPessoa.lua"); camAntiga.SetProperty("alvo", std::string("Carro"));
      GameObject& root = sc2.CreateGameObject("heroi"); root.SetAnimator(boneco.animation, "Assets/Models/boneco.glb");
      GameObject& part = sc2.CreateGameObject("heroi_parte"); part.SetMesh(boneco.parts[0].mesh, MeshSource::FromModel("Assets/Models/boneco.glb", boneco.parts[0].name, 0)); part.SetParent(&root);
      const SmartAnalysis h = AnalyzeObject(sc2, root);
      std::vector<std::string> notes;
      GameObject* j = ApplyPlayableCharacter(sc2, root, h, DefaultPlayableOptions(h), &notes);
      bool novaCamera = false; for (size_t i = 0; i < sc2.GetGameObjectCount(); ++i) if (sc2.GetGameObject(i)->FindMechanic("Câmera em terceira pessoa")) novaCamera = true;
      CHECK(j && !novaCamera && std::get<std::string>(camAntiga.GetProperties().at("alvo")) == "Jogador" && notes.back().find("CamAntiga") != std::string::npos);
      CHECK(DefaultEnemyOptions(h).name == "Inimigo");
    }
    sc.DestroyGameObject(&zumbi); sc.DestroyGameObject(&vazio); sc.Update(0.0f);

    // arquivo: tudo volta igual
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    { Scene copy; CHECK(SceneSerializer::LoadSceneFromString(copy, SceneSerializer::SaveSceneToString(sc), na));
      const GameObject* j2 = copy.FindGameObject("Jogador");
      CHECK(j2 && j2->FindMechanic("Controle de Personagem") && j2->GetBody().type == BodyType::Character && copy.FindGameObject("Guarda")->HasNavAgent()); }

    // ---- jogando: W anda para onde a camera olha, anima, pula, ataca; o guarda persegue e bate ----
    Input input; ScriptServices sv; sv.input = &input;
    int scriptErrors = 0; sv.onError = [&](const std::string& m) { ++scriptErrors; std::cout << "    erro: " << m << "\n"; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
    auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
    guarda->FindMechanic("Inimigo")->enabled = true;
    scripts.Start(); step(30);
    CHECK(modelo.GetAnimator().GetCurrentName() == "Idle");
    const Vector3 inicio = jogador->GetWorldPosition();
    const Vector3 olhar = sc.GetCamera().GetForward();
    key(SDL_SCANCODE_W, true); step(40);
    const Vector3 andou = jogador->GetWorldPosition() - inicio;
    CHECK(Vector3(andou.x, 0, andou.z).Length() > 1.5f && Vector3(andou.x, 0, andou.z).Normalized().Dot(Vector3(olhar.x, 0, olhar.z).Normalized()) > 0.8f);
    CHECK(modelo.GetAnimator().GetCurrentName() == "Walk");
    // vira para onde anda (frente +Z do modelo alinhada com o movimento)
    const float yaw = jogador->GetTransform().rotation.y;
    CHECK(Vector3(std::sin(yaw), 0, std::cos(yaw)).Dot(Vector3(andou.x, 0, andou.z).Normalized()) > 0.9f);
    key(SDL_SCANCODE_W, false); step(30);
    CHECK(modelo.GetAnimator().GetCurrentName() == "Idle");
    const float chaoY = jogador->GetWorldPosition().y;
    key(SDL_SCANCODE_SPACE, true); step(1); key(SDL_SCANCODE_SPACE, false); step(12);
    CHECK(jogador->GetWorldPosition().y > chaoY + 0.4f && modelo.GetAnimator().GetCurrentName() == "Jump");
    step(90); CHECK(std::fabs(jogador->GetWorldPosition().y - chaoY) < 0.1f);
    // camera segue atras
    CHECK((sc.GetCamera().GetPosition() - jogador->GetWorldPosition()).Length() < po.cameraDistance + 2.0f);
    // o guarda ve, persegue e bate (time 2 fere o time 1)
    for (int i = 0; i < 60 * 15 && jogador->GetHealthState().current >= 100.0f; ++i) step(1);
    CHECK(jogador->GetHealthState().current < 100.0f);
    // ataque do jogador: guarda na frente leva dano do clique
    const float vidaGuarda = guarda->GetHealthState().current;
    const Vector3 dg = guarda->GetWorldPosition() - jogador->GetWorldPosition();
    jogador->GetTransform().rotation.y = std::atan2(dg.x, dg.z);                                      // vira para o guarda
    SDL_Event click{}; click.type = SDL_EVENT_MOUSE_BUTTON_DOWN; click.button.button = SDL_BUTTON_LEFT; click.button.down = true;
    input.ProcessEvent(click); scripts.Update(1.0f / 60.0f); input.BeginFrame();
    SDL_Event up = click; up.type = SDL_EVENT_MOUSE_BUTTON_UP; up.button.down = false; input.ProcessEvent(up);
    CHECK(Vector3(dg.x, 0, dg.z).Length() > 1.6f || guarda->GetHealthState().current < vidaGuarda);
    CHECK(scriptErrors == 0);
    scripts.Stop();
    std::cout << "31 Smart Setup (Personagem Jogavel e Inimigo) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 32. Smart Setup: Veiculo, Porta, Coletavel; inventario entre cenas e no save
    const int before = fails;
    using namespace VertexEditor;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    Scene sc;
    GameObject& chao = sc.CreateGameObject("Chao"); chao.GetTransform().position = Vector3(0, -0.5f, 0); chao.SetBoxCollider(Vector3(60, 0.5f, 60));
    // ---- veiculo: corpo + 4 rodas sem nome de roda (achadas pela forma), eixo das rodas em X ----
    GameObject& carro = sc.CreateGameObject("carrinho"); carro.GetTransform().position = Vector3(3, 0, 2);
    GameObject& lataria = sc.CreateGameObject("lataria"); lataria.SetPrimitive(MeshSource::Cube()); lataria.SetParent(&carro);
    lataria.GetTransform().position = Vector3(0, 0.85f, 0); lataria.GetTransform().scale = Vector3(1.0f, 0.4f, 2.0f);
    std::vector<GameObject*> partesRoda;
    const Vector3 cantos[4] = { { 0.95f, 0.4f, 1.3f }, { -0.95f, 0.4f, 1.3f }, { 0.95f, 0.4f, -1.3f }, { -0.95f, 0.4f, -1.3f } };
    for (int i = 0; i < 4; ++i) {
      GameObject& r = sc.CreateGameObject(("p" + std::to_string(i)).c_str()); r.SetPrimitive(MeshSource::Cylinder()); r.SetParent(&carro);
      r.GetTransform().position = cantos[i]; r.GetTransform().scale = Vector3(0.4f, 0.15f, 0.4f); r.GetTransform().rotation = Vector3(0, 0, 3.14159265f * 0.5f);
      partesRoda.push_back(&r);
    }
    const SmartAnalysis va = AnalyzeObject(sc, carro);
    CHECK(va.valid && va.wheelIds.size() == 4u && !va.suggestions.empty() && va.suggestions.front().profile == SmartProfile::Vehicle && va.frontAxis == 0);
    CHECK(!va.Suggests(SmartProfile::PlayableCharacter) && !va.Suggests(SmartProfile::Door));
    std::vector<Matrix4> antesRodas; for (GameObject* r : partesRoda) antesRodas.push_back(r->GetWorldMatrix());
    std::vector<std::string> nota;
    GameObject* veiculo = ApplyVehicle(sc, carro, va, DefaultVehicleOptions(va), &nota);
    CHECK(veiculo && veiculo->HasVehicle() && veiculo->GetBody().type == BodyType::Dynamic && veiculo->FindMechanic("Controle de Veículo") && carro.GetParent() == veiculo);
    CHECK(veiculo->GetVehicle().wheelObjects.size() == 4u && veiculo->GetVehicle().wheelPositions.size() == 4u && veiculo->GetVehicle().wheelRadius > 0.3f &&
          veiculo->GetVehicle().wheelRadius < 0.5f && std::fabs(veiculo->GetVehicle().wheelWidth - 0.3f) < 0.05f);
    bool rodasNoLugar = true, pivosCertos = true;
    for (size_t i = 0; i < 4; ++i) {
      const GameObject* pivo = sc.FindGameObject(veiculo->GetVehicle().wheelObjects[i].c_str());
      if (!pivo || pivo->GetParent() != veiculo) pivosCertos = false;
      const Matrix4 depois = partesRoda[i]->GetWorldMatrix();
      for (int k = 0; k < 16; ++k) if (std::fabs(depois.m[k] - antesRodas[i].m[k]) > 2e-3f) rodasNoLugar = false;   // mesma posicao e giro no mundo
      if (!pivo || partesRoda[i]->GetParent() != pivo) pivosCertos = false;
    }
    CHECK(rodasNoLugar && pivosCertos);
    // ordem: 0 dianteira esquerda (+Z, +X), 1 dianteira direita, 2 traseira esquerda, 3 traseira direita
    const auto& wp = veiculo->GetVehicle().wheelPositions;
    CHECK(wp[0].z > 0 && wp[1].z > 0 && wp[2].z < 0 && wp[3].z < 0 && wp[0].x > wp[1].x && wp[2].x > wp[3].x);
    CHECK(!AnalyzeObject(sc, *veiculo).Suggests(SmartProfile::Vehicle) && AnalyzeObject(sc, carro).suggestions.empty());   // nao oferece de novo
    { // pelo nome tambem (wheel/roda/pneu)
      Scene s2; GameObject& m = s2.CreateGameObject("caminhao"); GameObject& b = s2.CreateGameObject("cabine"); b.SetPrimitive(MeshSource::Cube()); b.SetParent(&m);
      b.GetTransform().scale = Vector3(1.2f, 1, 3); b.GetTransform().position = Vector3(0, 1.5f, 0);
      for (int i = 0; i < 4; ++i) { GameObject& r = s2.CreateGameObject(("Roda_" + std::to_string(i)).c_str()); r.SetPrimitive(MeshSource::Sphere()); r.SetParent(&m);
        r.GetTransform().scale = Vector3(0.5f, 0.5f, 0.5f); r.GetTransform().position = Vector3(i % 2 ? -1.2f : 1.2f, 0.5f, i < 2 ? 2.0f : -2.0f); }
      const SmartAnalysis ca = AnalyzeObject(s2, m);
      CHECK(ca.wheelIds.size() == 4u && ca.wheelNames[0].rfind("Roda_", 0) == 0 && ca.suggestions.front().profile == SmartProfile::Vehicle);
    }
    // ---- porta: placa fina e alta, dobradica na ponta -X ----
    GameObject& placa = sc.CreateGameObject("porta_madeira"); placa.SetPrimitive(MeshSource::Cube()); placa.FitBoxColliderToMesh();
    placa.GetTransform().position = Vector3(-10, 1, 5); placa.GetTransform().scale = Vector3(0.6f, 1.0f, 0.05f);
    const SmartAnalysis da = AnalyzeObject(sc, placa);
    CHECK(da.valid && da.looksDoor && da.doorLongAxis == 0 && da.suggestions.front().profile == SmartProfile::Door && !da.Suggests(SmartProfile::PlayableCharacter));
    { GameObject& semNome = sc.CreateGameObject("placa"); semNome.SetPrimitive(MeshSource::Cube()); semNome.GetTransform().scale = Vector3(0.05f, 1.1f, 0.5f);
      const SmartAnalysis sa = AnalyzeObject(sc, semNome); CHECK(sa.looksDoor && sa.doorLongAxis == 2 && sa.Suggests(SmartProfile::Door)); sc.DestroyGameObject(&semNome); }
    DoorOptions dop = DefaultDoorOptions(da); dop.key = "Chave Azul"; dop.locked = true;
    GameObject* porta = ApplyDoor(sc, placa, da, dop);
    CHECK(porta && placa.GetParent() == porta && !placa.HasCollider() && porta->HasCollider() && porta->FindMechanic("Interagível") && porta->FindMechanic("Porta"));
    CHECK((porta->GetWorldPosition() - Vector3(-10.6f, 0, 5)).Length() < 1e-3f && (placa.GetWorldPosition() - Vector3(-10, 1, 5)).Length() < 1e-3f);
    CHECK((porta->GetCollider().offset - Vector3(0.6f, 1.0f, 0)).Length() < 1e-3f && std::get<std::string>(porta->FindMechanic("Porta")->params.at("chave")) == "Chave Azul");
    // ---- coletavel: moeda pequena, pelo nome ----
    GameObject& moeda = sc.CreateGameObject("moeda_ouro"); moeda.SetPrimitive(MeshSource::Cylinder()); moeda.SetCylinderCollider(1, 1);
    moeda.GetTransform().position = Vector3(0, 0.5f, -8); moeda.GetTransform().scale = Vector3(0.25f, 0.04f, 0.25f);
    const SmartAnalysis ma = AnalyzeObject(sc, moeda);
    CHECK(ma.looksCollectible && ma.itemName == "Moeda" && ma.itemCategory == "Moeda" && ma.suggestions.front().profile == SmartProfile::Collectible);
    GameObject* item = ApplyCollectible(sc, moeda, ma, DefaultCollectibleOptions(ma));
    CHECK(item == &moeda && !moeda.HasCollider() && moeda.FindMechanic("Coletável") && std::get<std::string>(moeda.FindMechanic("Coletável")->params.at("item")) == "Moeda");
    CHECK(!ApplyCollectible(sc, moeda, ma, DefaultCollectibleOptions(ma)) && AnalyzeObject(sc, moeda).suggestions.empty());   // ja e coletavel
    { GameObject& gema = sc.CreateGameObject("cristal_azul"); gema.SetPrimitive(MeshSource::Sphere()); gema.GetTransform().scale = Vector3(0.2f, 0.2f, 0.2f);
      const SmartAnalysis ga = AnalyzeObject(sc, gema); CHECK(ga.looksCollectible && ga.itemName == "Cristal azul" && ga.itemCategory == "Item"); sc.DestroyGameObject(&gema); }
    // arquivo
    { Scene copy; CHECK(SceneSerializer::LoadSceneFromString(copy, SceneSerializer::SaveSceneToString(sc), na));
      const GameObject* v2 = copy.FindGameObject(veiculo->GetName());
      CHECK(v2 && v2->HasVehicle() && v2->GetVehicle().wheelObjects == veiculo->GetVehicle().wheelObjects && copy.FindGameObject("Porta")->FindMechanic("Porta")); }

    // ---- jogando ----
    Input input; ScriptServices sv; sv.input = &input;
    int scriptErrors = 0; sv.onError = [&](const std::string& m) { ++scriptErrors; std::cout << "    erro: " << m << "\n"; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    GameObject& heroi = sc.CreateGameObject("Heroi"); heroi.GetTransform().position = Vector3(-30, 0.5f, -30);
    heroi.GetMechanics().push_back(Mechanic::Make("Inventário", "Assets/Mechanics/Inventario.lua"));
    auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
    auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << err << "\n"; return ok; };
    scripts.ResetGameData(); scripts.Start(); step(30);
#ifdef VERTEX_USE_JOLT
    { // dirigir: W anda para a frente (+Z) e as rodas giram
      const Vector3 inicio = veiculo->GetWorldPosition();
      const GameObject* pivo = sc.FindGameObject(veiculo->GetVehicle().wheelObjects[2].c_str());
      const Vector3 giroAntes = pivo->GetTransform().rotation;
      key(SDL_SCANCODE_W, true); step(180);
      const Vector3 andou = veiculo->GetWorldPosition() - inicio;
      CHECK(andou.z > 2.0f && std::fabs(andou.x) < andou.z * 0.5f && veiculo->GetVehicle().speed > 5.0f);
      CHECK((pivo->GetTransform().rotation - giroAntes).Length() > 0.1f);
      CHECK(std::fabs(veiculo->GetWorldPosition().y - inicio.y) < 0.6f);              // assentou nas rodas (nem afundou nem voou)
      step(120); key(SDL_SCANCODE_W, false);
      CHECK(veiculo->GetVehicle().gear >= 2);                                            // 4x4 nao patina: o cambio sobe marcha
    }
#endif
    // porta trancada exige a Chave Azul; com ela, gira na dobradica
    heroi.GetTransform().position = Vector3(-10, 0.5f, 6.5f); step(2);
    CHECK(lua("Scene.Find('Porta'):GetMechanic('Porta'):Abrir(Scene.Find('Heroi'))")); step(60);
    CHECK(std::fabs(porta->GetTransform().rotation.y) < 1e-3f);
    CHECK(lua("Scene.Find('Heroi'):GetMechanic('Inventário'):Add('Chave Azul', 1, 'Chave'); Scene.Find('Porta'):GetMechanic('Porta'):Abrir(Scene.Find('Heroi'))")); step(60);
    CHECK(std::fabs(porta->GetTransform().rotation.y - 3.14159265f * 0.5f) < 0.01f);
    CHECK((placa.GetWorldPosition() - Vector3(-10.6f, 1, 4.4f)).Length() < 0.05f);   // girou na ponta, nao no meio
    // moeda: encostou, pegou
    heroi.GetTransform().position = Vector3(0, 0.5f, -8); step(3);
    CHECK(!moeda.IsActive() && lua("assert(Scene.Find('Heroi'):GetMechanic('Inventário'):Count('Moeda') == 1)"));
    // ---- inventario entre cenas e no save ----
    CHECK(lua("local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); inv:Add('Espada', 1, 'Equipamento'); inv:Equip('Espada'); Game.data.pontos = 7"));
    scripts.Stop();
    sc.Clear();                                                                          // "outra cena"
    GameObject& heroi2 = sc.CreateGameObject("Heroi"); heroi2.GetMechanics().push_back(Mechanic::Make("Inventário", "Assets/Mechanics/Inventario.lua"));
    heroi2.GetMechanics()[0].params["itensIniciais"] = std::string("Pedra:5");
    scripts.Start(); step(2);
    CHECK(lua("local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); assert(inv:Has('Espada') and inv:Count('Moeda') == 1 and inv.equipado == 'Espada' and not inv:Has('Pedra')); assert(Game.data.pontos == 7)"));
    CHECK(lua("assert(Save.Write('teste_inventario'))"));
    scripts.Stop(); scripts.ResetGameData(); scripts.Start(); step(2);                // jogo novo: comeca com os itens iniciais
    CHECK(lua("local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); assert(inv:Count('Pedra') == 5 and not inv:Has('Espada')); assert(Game.data.pontos == nil)"));
    CHECK(lua("assert(Save.Read('teste_inventario')); local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); inv:Carregar(); assert(inv:Has('Espada') and inv.equipado == 'Espada' and not inv:Has('Pedra')); Save.Delete('teste_inventario')"));
    CHECK(lua("local inv = Scene.Find('Heroi'):GetMechanic('Inventário'); local n = #Save.Get('inventario').itens; inv.guardar = false; inv:Add('Nada', 1); assert(#Save.Get('inventario').itens == n)"));   // desligado: nao grava
    CHECK(scriptErrors == 0);
    scripts.Stop();
    std::cout << "32 Smart Setup (Veiculo, Porta, Coletavel) e inventario salvo " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 33. Prefabs ligados: overrides, propagar, acrescentados, reverter, aplicar, desligar, arquivo
    const int before = fails;
    struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
    const std::string src = "Prefabs/caixote.vprefab";
    Scene sc;
    // modelo original
    GameObject& c = sc.CreateGameObject("Caixote"); c.SetPrimitive(MeshSource::Cube()); c.GetMaterial().SetBaseColor(Vector3(1, 0, 0));
    c.GetTransform().position = Vector3(5, 0, 5); c.SetBoxCollider(Vector3(1, 1, 1));
    GameObject& t = sc.CreateGameObject("Tampa"); t.SetPrimitive(MeshSource::Cube()); t.SetParent(&c); t.GetTransform().position = Vector3(0, 1.1f, 0);
    const std::string v1 = Prefabs::MakePrefabText(sc, c);
    CHECK(c.GetPrefabNode() == 1u && t.GetPrefabNode() == 2u && v1.find("\"prefabNode\": 2") != std::string::npos && v1.find("\"prefab\"") == std::string::npos);
    sc.DestroyGameObject(&c);
    auto spawn = [&](const std::string& text, const Vector3& at) {
      GameObject* r = SceneSerializer::InstantiatePrefabFromString(sc, text, na); r->SetPrefabSource(src); r->GetTransform().position = at; return r; };
    auto child = [&](GameObject* root, const char* name) -> GameObject* {
      for (size_t i = 0; i < sc.GetGameObjectCount(); ++i) { GameObject* o = sc.GetGameObject(i); if (o->GetParent() == root && std::string(o->GetName()) == name) return o; } return nullptr; };
    GameObject* a = spawn(v1, Vector3(-3, 0, 0));
    GameObject* b = spawn(v1, Vector3(3, 0, 0));
    CHECK(Prefabs::FindInstances(sc, src).size() == 2u && Prefabs::FindInstanceRoot(*child(a, "Tampa")) == a && child(a, "Tampa")->GetPrefabNode() == 2u);
    // B: tampa azul (override); A: so muda de lugar (nao conta)
    child(b, "Tampa")->GetMaterial().SetBaseColor(Vector3(0, 0, 1));
    CHECK(Prefabs::RefreshOverrides(sc, *a, v1) == 0 && Prefabs::RefreshOverrides(sc, *b, v1) == 1);
    CHECK(child(b, "Tampa")->GetPrefabOverrides().size() == 1u && child(b, "Tampa")->GetPrefabOverrides()[0] == "material.color");
    // A ganha um objeto so dele
    GameObject& bandeira = sc.CreateGameObject("Bandeira"); bandeira.SetParent(child(a, "Tampa"));
    CHECK(Prefabs::RefreshOverrides(sc, *a, v1) == 0);
    // editar o prefab: caixote verde, tampa amarela, ganha uma alca
    GameObject* edit = SceneSerializer::InstantiatePrefabFromString(sc, v1, na);
    edit->GetMaterial().SetBaseColor(Vector3(0, 1, 0)); child(edit, "Tampa")->GetMaterial().SetBaseColor(Vector3(1, 1, 0));
    GameObject& alca = sc.CreateGameObject("Alca"); alca.SetParent(edit);
    const std::string v2 = Prefabs::MakePrefabText(sc, *edit);
    CHECK(alca.GetPrefabNode() == 3u);
    sc.DestroyGameObject(edit);
    a = Prefabs::Sync(sc, *a, v2, na); b = Prefabs::Sync(sc, *b, v2, na);
    CHECK(a && b && a->GetPrefabSource() == src && Prefabs::FindInstances(sc, src).size() == 2u);
    CHECK((a->GetTransform().position - Vector3(-3, 0, 0)).Length() < 1e-4f && (b->GetTransform().position - Vector3(3, 0, 0)).Length() < 1e-4f);   // lugar da copia fica
    CHECK((a->GetMaterial().GetBaseColor() - Vector3(0, 1, 0)).Length() < 1e-4f && (b->GetMaterial().GetBaseColor() - Vector3(0, 1, 0)).Length() < 1e-4f);
    CHECK((child(a, "Tampa")->GetMaterial().GetBaseColor() - Vector3(1, 1, 0)).Length() < 1e-4f);    // sem override: pegou o amarelo
    CHECK((child(b, "Tampa")->GetMaterial().GetBaseColor() - Vector3(0, 0, 1)).Length() < 1e-4f);    // override: continua azul
    CHECK(child(a, "Alca") && child(b, "Alca") && child(child(a, "Tampa"), "Bandeira") && !child(child(b, "Tampa"), "Bandeira"));
    CHECK(Prefabs::CountOverrides(sc, *b) == 1 && Prefabs::RefreshOverrides(sc, *b, v2) == 1);
    // reverter B: tampa volta ao amarelo do prefab
    b = Prefabs::Revert(sc, *b, v2, na);
    CHECK(b && (child(b, "Tampa")->GetMaterial().GetBaseColor() - Vector3(1, 1, 0)).Length() < 1e-4f && Prefabs::CountOverrides(sc, *b) == 0);
    CHECK((b->GetTransform().position - Vector3(3, 0, 0)).Length() < 1e-4f);
    // aplicar A no prefab: cor branca vai para o prefab, mas o lugar da raiz nao
    a->GetMaterial().SetBaseColor(Vector3(1, 1, 1)); a->SetName("Caixote do canto");
    const std::string v3 = Prefabs::ApplyText(sc, *a, v2);
    CHECK(v3.find("Caixote do canto") == std::string::npos && v3.find("Bandeira") != std::string::npos);
    { Scene tmp; GameObject* r = SceneSerializer::InstantiatePrefabFromString(tmp, v3, na);
      CHECK(r && (r->GetMaterial().GetBaseColor() - Vector3(1, 1, 1)).Length() < 1e-4f && (r->GetTransform().position - Vector3(5, 0, 5)).Length() < 1e-4f && std::string(r->GetName()) == "Caixote"); }
    Prefabs::RefreshOverrides(sc, *b, v2); b = Prefabs::Sync(sc, *b, v3, na);
    CHECK(b && (b->GetMaterial().GetBaseColor() - Vector3(1, 1, 1)).Length() < 1e-4f && child(child(b, "Tampa"), "Bandeira"));   // bandeira agora e do prefab
    // tirar algo do prefab tira das copias
    { GameObject* e2 = SceneSerializer::InstantiatePrefabFromString(sc, v3, na); sc.DestroyGameObject(child(e2, "Alca"));
      const std::string v4 = Prefabs::MakePrefabText(sc, *e2); sc.DestroyGameObject(e2);
      Prefabs::RefreshOverrides(sc, *b, v3); b = Prefabs::Sync(sc, *b, v4, na); CHECK(b && !child(b, "Alca") && child(b, "Tampa")); }
    // texto quebrado: copia fica como esta
    CHECK(Prefabs::Sync(sc, *b, "{ quebrado", na) == nullptr && Prefabs::FindInstances(sc, src).size() == 2u);
    // arquivo da cena guarda ligacao, numero e overrides
    child(b, "Tampa")->GetMaterial().SetBaseColor(Vector3(0.2f, 0.2f, 0.2f)); Prefabs::RefreshOverrides(sc, *b, v3);
    { Scene copy; CHECK(SceneSerializer::LoadSceneFromString(copy, SceneSerializer::SaveSceneToString(sc), na));
      const auto roots = Prefabs::FindInstances(copy, src); int comOverride = 0;
      for (size_t i = 0; i < copy.GetGameObjectCount(); ++i) { const GameObject* o = copy.GetGameObject(i); if (std::string(o->GetName()) == "Tampa" && o->GetPrefabNode() == 2u && o->GetPrefabOverrides().size() == 1u) ++comOverride; }
      CHECK(roots.size() == 2u && comOverride == 1); }
    // desfazer ligacao
    Prefabs::Unlink(sc, *a);
    CHECK(a->GetPrefabSource().empty() && child(a, "Tampa")->GetPrefabNode() == 0u && Prefabs::FindInstances(sc, src).size() == 1u && !Prefabs::FindInstanceRoot(*child(a, "Tampa")));
    { // escala da raiz: segue o prefab, a nao ser que a copia tenha mudado
      Scene s2; GameObject& r = s2.CreateGameObject("Barril"); r.SetPrimitive(MeshSource::Cylinder());
      const std::string p1 = Prefabs::MakePrefabText(s2, r); s2.DestroyGameObject(&r);
      GameObject* x = SceneSerializer::InstantiatePrefabFromString(s2, p1, na); x->SetPrefabSource("b"); x->GetTransform().position = Vector3(1, 0, 0);
      GameObject* y = SceneSerializer::InstantiatePrefabFromString(s2, p1, na); y->SetPrefabSource("b"); y->GetTransform().scale = Vector3(3, 3, 3);
      CHECK(Prefabs::RefreshOverrides(s2, *x, p1) == 0 && Prefabs::RefreshOverrides(s2, *y, p1) == 1);
      GameObject* e = SceneSerializer::InstantiatePrefabFromString(s2, p1, na); e->GetTransform().scale = Vector3(2, 2, 2);
      const std::string p2 = Prefabs::MakePrefabText(s2, *e); s2.DestroyGameObject(e);
      x = Prefabs::Sync(s2, *x, p2, na); y = Prefabs::Sync(s2, *y, p2, na);
      CHECK(x && y && std::fabs(x->GetTransform().scale.x - 2) < 1e-4f && std::fabs(y->GetTransform().scale.x - 3) < 1e-4f && std::fabs(x->GetTransform().position.x - 1) < 1e-4f); }
    // comparador
    const auto d = Prefabs::DiffFields(R"({"a":1,"m":{"c":[1,2,3],"r":0.5},"x":true})", R"({"a":1.00001,"m":{"c":[1,2,4],"r":0.5},"y":1})");
    CHECK(d.size() == 3u && d[0] == "m.c" && d[1] == "x" && d[2] == "y");
    std::cout << "33 prefabs ligados (overrides, propagar, reverter, aplicar) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 34. Telas de UI (.vui): ancoras, arrastar, arquivo, valores do jogo e botoes no jogo
    const int before = fails;
    namespace fs = std::filesystem;
    UILayout ui;
    UIElement a; a.name = "Pontos"; a.type = UIElementType::Text; a.anchor = UIAnchor::TopLeft; a.x = 20; a.y = 10; a.width = 200; a.height = 40; a.text = "Pontos: {pontos}";
    UIElement b; b.name = "Vida"; b.type = UIElementType::Bar; b.anchor = UIAnchor::TopRight; b.x = -20; b.y = 10; b.width = 300; b.height = 30; b.value = "Jogador.vida";
    UIElement c; c.name = "Jogar"; c.type = UIElementType::Button; c.anchor = UIAnchor::Center; c.x = 0; c.y = 40; c.width = 260; c.height = 60; c.text = "Jogar";
    c.action = UIAction::LoadScene; c.target = "Scenes/fase1.vscene";
    UIElement d; d.name = "Versao"; d.type = UIElementType::Text; d.anchor = UIAnchor::BottomRight; d.x = -10; d.y = -10; d.width = 100; d.height = 20; d.visible = false;
    ui.elements = { a, b, c, d };
    // ancoras na resolucao de referencia e em 1920x1080 (escala 1.5) e 4:3 (escala pelo menor lado)
    UIRect r = ui.Rect(ui.elements[0], 1280, 720); CHECK(r.x == 20 && r.y == 10 && r.width == 200);
    r = ui.Rect(ui.elements[1], 1280, 720); CHECK(r.x == 1280 - 20 - 300 && r.y == 10);
    r = ui.Rect(ui.elements[2], 1280, 720); CHECK(r.x == 640 - 130 && r.y == 360 + 40 - 30);
    r = ui.Rect(ui.elements[3], 1280, 720); CHECK(r.x == 1280 - 10 - 100 && r.y == 720 - 10 - 20);
    r = ui.Rect(ui.elements[1], 1920, 1080); CHECK(std::fabs(ui.Scale(1920, 1080) - 1.5f) < 1e-5f && std::fabs(r.x - (1920 - 30 - 450)) < 1e-3f && std::fabs(r.y - 15) < 1e-3f);
    r = ui.Rect(ui.elements[1], 1024, 768); CHECK(std::fabs(ui.Scale(1024, 768) - 0.8f) < 1e-5f && std::fabs(r.x + r.width - (1024 - 16)) < 1e-3f);   // continua no canto direito
    // arrastar: PlaceAt e o inverso de Rect, para qualquer ancora
    { bool ok = true; for (int an = 0; an < 9; ++an) { UIElement e = c; e.anchor = static_cast<UIAnchor>(an); ui.PlaceAt(e, 100, 200, 1600, 900);
        const UIRect q = ui.Rect(e, 1600, 900); if (std::fabs(q.x - 100) > 1e-3f || std::fabs(q.y - 200) > 1e-3f) ok = false; } CHECK(ok); }
    // clique: o de cima ganha; escondido so com onlyVisible = false
    CHECK(ui.HitTest(640, 400, 1280, 720) == 2 && ui.HitTest(5, 5, 1280, 720) == -1 && ui.HitTest(1200, 700, 1280, 720) == -1 && ui.HitTest(1200, 700, 1280, 720, false) == 3);
    CHECK(ui.UniqueName("Jogar") == "Jogar 2" && ui.UniqueName("Novo") == "Novo" && ui.Find("Vida") == 1);
    // arquivo ida e volta
    { UILayout copy; std::string error; CHECK(copy.LoadFromString(ui.SaveToString(), error) && copy.SaveToString() == ui.SaveToString() && copy.elements.size() == 4u);
      CHECK(copy.elements[2].action == UIAction::LoadScene && copy.elements[2].target == "Scenes/fase1.vscene" && !copy.elements[3].visible && copy.elements[1].value == "Jogador.vida");
      CHECK(!copy.LoadFromString("{ quebrado", error) && copy.elements.size() == 4u && !copy.LoadFromString(R"({"format":"vertex-scene"})", error)); }
    // valores do jogo nos textos
    UIBindings bind;
    bind.text = [](const std::string& k, std::string& o) { if (k == "nome") { o = "Leo"; return true; } return false; };
    bind.number = [](const std::string& k, float& v, float& m) { if (k == "pontos") { v = 42; return true; } if (k == "tempo") { v = 3.25f; m = 0; return true; } return false; };
    CHECK(UIFormat("Pontos: {pontos}", bind) == "Pontos: 42" && UIFormat("{nome} {tempo}s", bind) == "Leo 3.2s" && UIFormat("{x} {", bind) == "? {" && UIFormat("sem chave", bind) == "sem chave");

    // no jogo: tela no objeto, texto/barra com valores, botoes fazem as acoes
    const std::string dir = (fs::temp_directory_path() / "vertex_ui_teste").generic_string();   // "/" tambem no Windows (o caminho vai dentro de texto Lua)
    fs::create_directories(dir);
    UILayout menu; UIElement fechar = c; fechar.name = "Fechar"; fechar.action = UIAction::CloseScreen; fechar.anchor = UIAnchor::TopLeft; fechar.x = 0; fechar.y = 0; fechar.width = 100; fechar.height = 50;
    UIElement aviso = c; aviso.name = "Avisar"; aviso.action = UIAction::Event; aviso.anchor = UIAnchor::TopLeft; aviso.x = 200; aviso.y = 0; aviso.width = 100; aviso.height = 50;
    UIElement jogar = c; jogar.anchor = UIAnchor::TopLeft; jogar.x = 400; jogar.y = 0; jogar.width = 100; jogar.height = 50;
    menu.elements = { fechar, aviso, jogar };
    { std::ofstream f(dir + "/menu.vui"); f << menu.SaveToString(); }
    Scene sc; Input input; ScriptServices sv; sv.input = &input; UIRenderer uiRenderer; sv.ui = &uiRenderer;
    float mx = 0, my = 0; sv.mousePosition = [&](float& x, float& y) { x = mx; y = my; }; sv.viewSize = [](float& w, float& h) { w = 1280; h = 720; };
    std::string loaded; sv.loadScene = [&](const std::string& path) { loaded = path; };
    int scriptErrors = 0; sv.onError = [&](const std::string& m) { ++scriptErrors; std::cout << "    erro: " << m << "\n"; };
    GameObject& tela = sc.CreateGameObject("Tela: menu"); tela.SetUIScreen(dir + "/menu.vui");
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv)); scripts.Start();
    auto clickAt = [&](float x, float y) {
      mx = x; my = y; scripts.Update(1.0f / 60.0f); input.BeginFrame();   // mouse chega no botao
      SDL_Event e{}; e.type = SDL_EVENT_MOUSE_BUTTON_DOWN; e.button.button = SDL_BUTTON_LEFT; e.button.down = true; input.ProcessEvent(e);
      scripts.Update(1.0f / 60.0f); input.BeginFrame();
      SDL_Event u = e; u.type = SDL_EVENT_MOUSE_BUTTON_UP; u.button.down = false; input.ProcessEvent(u); };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << err << "\n"; return ok; };
    clickAt(250, 25);                                                   // "Avisar": so avisa o Lua
    scripts.Update(1.0f / 60.0f); input.BeginFrame();                   // o Lua ve o clique no frame seguinte
    CHECK(lua("assert(UI.Clicked('Avisar') and not UI.Clicked('Jogar'))") && tela.IsActive());
    scripts.Update(1.0f / 60.0f); input.BeginFrame();
    CHECK(lua("assert(UI.Clicked('Avisar') == false)"));               // dura um frame
    clickAt(450, 25);                                                   // "Jogar": carrega a cena
    CHECK(loaded == "Scenes/fase1.vscene");
    clickAt(50, 25);                                                    // "Fechar": desliga a tela
    CHECK(!tela.IsActive() && lua("assert(not UI.IsShown('" + dir + "/menu.vui'))"));
    CHECK(lua("UI.Show('" + dir + "/menu.vui')") && tela.IsActive() && lua("assert(UI.IsShown('" + dir + "/menu.vui'))"));
    CHECK(lua("UI.Hide('" + dir + "/menu.vui'); UI.SetText('Jogar', 'Começar'); UI.ClearText('Jogar')") && !tela.IsActive());
    // tela que nao existe: avisa uma vez e nao derruba
    GameObject& quebrada = sc.CreateGameObject("Tela: x"); quebrada.SetUIScreen(dir + "/nao_existe.vui");
    const int errosAntes = scriptErrors; scripts.Update(1.0f / 60.0f); scripts.Update(1.0f / 60.0f);
    CHECK(scriptErrors == errosAntes + 1);
    scripts.Stop();
    // arquivo da cena guarda a tela
    { struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      Scene copy; CHECK(SceneSerializer::LoadSceneFromString(copy, SceneSerializer::SaveSceneToString(sc), na) && copy.FindGameObject("Tela: menu")->GetUIScreen() == dir + "/menu.vui"); }
    fs::remove_all(dir);
    std::cout << "34 telas de UI (ancoras, arquivo, valores, botoes no jogo) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 35. Perfilador: mede so ligado, secoes, historico, picos, memoria
    const int before = fails;
    Profiler& p = Profiler::Get();
    p.SetEnabled(false);
    const int id = p.Register("Teste dormir");
    CHECK(p.Register("Teste dormir") == id);
    { ProfileScope scope(id); SDL_Delay(3); }
    p.SetEnabled(true);
    CHECK(p.Sections()[static_cast<size_t>(id)].last == 0.0f && p.FramesMeasured() == 0);   // desligado nao contou
    for (int f = 0; f < 5; ++f) { p.BeginFrame(); { ProfileScope a(id); SDL_Delay(2); } { ProfileScope b(id); SDL_Delay(1); } p.EndFrame(); }
    const auto& sec = p.Sections()[static_cast<size_t>(id)];
    CHECK(p.FramesMeasured() == 5 && sec.calls == 2 && sec.last >= 2.9f && sec.average >= 2.5f && sec.peak >= sec.last && p.LastFrame() >= sec.last);
    CHECK(p.HistoryCursor() == 5u && p.FrameHistory()[4] >= 2.9f && sec.history[4] >= 2.9f);
    { // marca da cena: Fisica aparece quando a cena atualiza
      Scene sc; GameObject& caixa = sc.CreateGameObject("caixa"); caixa.SetBoxCollider(Vector3(0.5f, 0.5f, 0.5f)); caixa.GetBody().type = BodyType::Dynamic;
      p.BeginFrame(); sc.Update(1.0f / 60.0f); p.EndFrame();
      bool fisica = false; for (const auto& s2 : p.Sections()) if (s2.name == "Física" && s2.calls == 1) fisica = true;
      CHECK(fisica); }
    p.ResetPeaks(); CHECK(std::fabs(p.PeakFrame() - p.LastFrame()) < 1e-6f);
    p.SetEnabled(false); p.BeginFrame(); p.EndFrame(); CHECK(p.FramesMeasured() == 6);   // desligado: nao fecha frame
    CHECK(Profiler::ProcessMemoryMB() > 1.0f);
    { Scene sc; ScriptServices sv; ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv) && scripts.GetLuaMemoryKB() > 1.0f && scripts.GetInstanceCount() == 0); }
    std::cout << "35 perfilador " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 36. Scripts visuais (.vgraph): ligar blocos, traduzir para Lua e rodar no jogo
    const int before = fails;
    namespace fs = std::filesystem;
    VisualGraph g;
    auto add = [&g](const std::string& type, std::map<std::string, std::string> values = {}) {
      GraphNode n; n.id = g.NextId(); n.type = type; n.values = std::move(values); g.nodes.push_back(n); return n.id; };
    CHECK(VisualNodeCatalog().size() >= 50u && FindNodeDef("event.start") && FindNodeDef("action.move")->Input("velocidade")->kind == PinKind::Vector);
    // Ao comecar: guarda pontos = 5 e escreve no console
    const int start = add("event.start");
    const int guardar = add("action.setData", { { "chave", "pontos" }, { "valor", "5" } });
    const int log = add("action.log", { { "texto", "comecou" } });
    CHECK(g.Link(start, "then", guardar, "in") && g.Link(guardar, "then", log, "in"));
    // Ao comecar (outro): Esperar 0.5 s e guardar esperou = true
    const int start2 = add("event.start"); const int espera = add("flow.wait", { { "segundos", "0.5" } });
    const int esperou = add("action.setData", { { "chave", "esperou" }, { "valor", "true" } });
    CHECK(g.Link(start2, "then", espera, "in") && g.Link(espera, "then", esperou, "in"));
    // Repetir 3 vezes: soma 1 em "voltas"
    const int start3 = add("event.start"); const int rep = add("flow.repeat", { { "vezes", "3" } });
    const int soma = add("action.addData", { { "chave", "voltas" }, { "quantidade", "1" } });
    CHECK(g.Link(start3, "then", rep, "in") && g.Link(rep, "each", soma, "in"));
    // A cada frame: mover este objeto para frente (2 m/s)
    const int upd = add("event.update"); const int mover = add("action.move", { { "velocidade", "0,0,2" } });
    CHECK(g.Link(upd, "then", mover, "in"));
    // A cada 0.25 s: soma 1 em "tique"
    const int timer = add("event.timer", { { "segundos", "0.25" } }); const int tique = add("action.addData", { { "chave", "tique" } });
    CHECK(g.Link(timer, "then", tique, "in"));
    // Tecla E: Se (pontos > 3) desliga a "Porta", senao escreve
    const int tecla = add("event.key", { { "tecla", "E" } }); const int se = add("flow.if");
    const int cmp = add("math.compare", { { "op", ">" }, { "b", "3" } }); const int ler = add("value.getData", { { "chave", "pontos" } });
    const int achar = add("value.find", { { "nome", "Porta" } }); const int desligar = add("action.setActive", { { "ligado", "false" } });
    const int senao = add("action.log", { { "texto", "poucos pontos" } });
    CHECK(g.Link(tecla, "then", se, "in") && g.Link(ler, "valor", cmp, "a") && g.Link(cmp, "r", se, "condicao") &&
          g.Link(se, "yes", desligar, "in") && g.Link(achar, "objeto", desligar, "objeto") && g.Link(se, "no", senao, "in"));
    // Ao levar dano: guarda o dano ("Juntar texto" com a quantidade)
    const int dano = add("event.damage"); const int guardaDano = add("action.setData", { { "chave", "dano" } });
    const int junta = add("text.join", { { "a", "levou " } });
    CHECK(g.Link(dano, "then", guardaDano, "in") && g.Link(dano, "quantidade", junta, "b") && g.Link(junta, "r", guardaDano, "valor"));
    // regras dos fios
    std::string why;
    CHECK(!g.CanLink(upd, "dt", mover, "in", &why) && why.find("fluxo") != std::string::npos);       // dado no fluxo
    CHECK(!g.CanLink(achar, "objeto", cmp, "a", nullptr) == false);                                    // objeto -> qualquer: pode
    CHECK(!g.CanLink(upd, "dt", desligar, "objeto", &why) && why.find("tipos") != std::string::npos);  // numero -> objeto: nao
    CHECK(!g.CanLink(se, "yes", se, "in", nullptr));                                                    // nele mesmo
    { VisualGraph t = g; CHECK(t.Link(start, "then", log, "in") && t.links.size() == g.links.size()); }  // fluxo: substitui a saida
    // traducao
    const CompileResult r = CompileToLua(g, "Teste Grafico");
    if (!r.ok) for (const auto& e : r.errors) std::cout << "    " << e << "\n";
    CHECK(r.ok && r.lua.find("function Teste_Grafico:Start()") != std::string::npos && r.lua.find("coroutine.yield(0.5)") != std::string::npos &&
          r.lua.find("Input.WasKeyPressed(\"E\")") != std::string::npos && r.lua.find("OnDamage") != std::string::npos && r.warnings.empty());
    // arquivo ida e volta
    { VisualGraph copy; std::string error; CHECK(copy.LoadFromString(g.SaveToString(), error) && copy.SaveToString() == g.SaveToString() && copy.links.size() == g.links.size());
      CHECK(!copy.LoadFromString("{ quebrado", error) && copy.nodes.size() == g.nodes.size()); }
    // erros: laco sem fim, valor no fluxo, bloco desconhecido
    { VisualGraph bad = g; const int a = bad.NextId(); bad.nodes.push_back({ a, "action.log", 0, 0, {}, "" });
      const int b2 = a + 1; bad.nodes.push_back({ b2, "action.log", 0, 0, {}, "" });
      bad.links.push_back({ log, "then", a, "in" }); bad.links.push_back({ a, "then", b2, "in" }); bad.links.push_back({ b2, "then", a, "in" });
      const CompileResult br = CompileToLua(bad, "x"); CHECK(!br.ok && br.errors[0].find("laço") != std::string::npos); }
    { VisualGraph bad; bad.nodes.push_back({ 1, "event.start", 0, 0, {}, "" }); bad.nodes.push_back({ 2, "value.number", 0, 0, {}, "" });
      bad.links.push_back({ 1, "then", 2, "in" }); bad.nodes.push_back({ 3, "nao.existe", 0, 0, {}, "" });
      const CompileResult br = CompileToLua(bad, "x"); CHECK(!br.ok && br.errors.size() == 2u); }
    { VisualGraph solto; solto.nodes.push_back({ 1, "action.log", 0, 0, {}, "" }); const CompileResult sr = CompileToLua(solto, "x");
      CHECK(sr.ok && sr.warnings.size() == 1u && sr.warnings[0].find("não está ligado") != std::string::npos); }
    { VisualGraph t = g; t.Remove(se); CHECK(!t.Find(se) && !t.LinkInto(desligar, "in") && t.links.size() < g.links.size()); }

    // rodando no jogo
    const std::string dir = (fs::temp_directory_path() / "vertex_grafico_teste").string();
    fs::create_directories(dir);
    { std::ofstream f(dir + "/robo.vgraph"); f << g.SaveToString(); }
    Scene sc; Input input; ScriptServices sv; sv.input = &input;
    int scriptErrors = 0; std::vector<std::string> logs;
    sv.onError = [&](const std::string& m) { ++scriptErrors; std::cout << "    erro: " << m << "\n"; };
    GameObject& robo = sc.CreateGameObject("Robo"); robo.SetScript(dir + "/robo.vgraph"); robo.AddHealth();
    GameObject& porta = sc.CreateGameObject("Porta");
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
    auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << err << "\n"; return ok; };
    scripts.ResetGameData(); scripts.Start(); step(1);
    CHECK(lua("assert(Game.data.pontos == 5 and Game.data.voltas == 3 and Game.data.esperou == nil)"));
    step(40);                                                                     // 0.5 s depois: esperou
    CHECK(lua("assert(Game.data.esperou == true)"));
    CHECK(robo.GetTransform().position.z > 1.2f && robo.GetTransform().position.z < 1.6f);   // ~0.68 s a 2 m/s
    CHECK(lua("assert(Game.data.tique >= 2 and Game.data.tique <= 3)"));
    key(SDL_SCANCODE_E, true); step(1); key(SDL_SCANCODE_E, false); step(1);
    CHECK(!porta.IsActive());                                                     // pontos (5) > 3: desligou a porta
    CHECK(lua("Scene.Find('Robo'):Damage(7)") && lua("assert(Game.data.dano == 'levou 7')"));
    CHECK(scriptErrors == 0);
    // salvar o .vgraph no Play recarrega (como um .lua)
    { VisualGraph g2 = g; g2.Find(guardar)->values["valor"] = "9"; std::ofstream f(dir + "/robo.vgraph"); f << g2.SaveToString(); }
    fs::last_write_time(dir + "/robo.vgraph", fs::file_time_type::clock::now() + std::chrono::seconds(2));
    CHECK(scripts.ReloadChangedScripts() == 1);
    // grafico com erro: avisa e nao derruba
    { std::ofstream f(dir + "/quebrado.vgraph"); f << "{ nada"; }
    GameObject& q = sc.CreateGameObject("Q"); q.SetScript(dir + "/quebrado.vgraph");
    step(2); CHECK(scriptErrors >= 1);
    scripts.Stop();
    fs::remove_all(dir);
    std::cout << "36 scripts visuais (blocos, traducao, rodando) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 37. Jogo de corrida (Assets/Scenes/corrida.vscene): carrega, scripts rodam, o jogador dirige e a IA anda na pista
    const int before = fails;
    struct CpuAssets : AssetProvider {
      std::map<std::string, std::unique_ptr<Model>> models;
      Texture* LoadTexture(const std::string&) override { return nullptr; }
      const Model* LoadModel(const std::string& path) override {
        auto& m = models[path];
        if (!m) { m = std::make_unique<Model>(); if (!GltfLoader::Load(path, *m)) m->parts.clear(); }
        return m.get();
      }
    } assets;
    Scene sc;
    CHECK(SceneSerializer::LoadScene(sc, "Assets/Scenes/corrida.vscene", assets));
    GameObject* terreno = sc.FindGameObject("Terreno");
    CHECK(terreno && terreno->HasTerrain() && terreno->GetTerrain().layers.size() == 8u && terreno->GetTerrain().foliage.size() > 50000u);
    CHECK(sc.FindGameObject("Lago") && sc.FindGameObject("Lago")->HasWater());
    int pistaPartes = 0;
    if (GameObject* pista = sc.FindGameObject("Pista"))
      for (size_t i = 0; i < sc.GetGameObjectCount(); ++i) if (sc.GetGameObject(i)->GetParent() == pista && sc.GetGameObject(i)->GetMesh() && sc.GetGameObject(i)->HasCollider()) ++pistaPartes;
    CHECK(pistaPartes >= 1);
    GameObject* carro = sc.FindGameObject("Carro");
    GameObject* rival = sc.FindGameObject("Rival 1");
    CHECK(carro && carro->HasVehicle() && carro->FindMechanic("Controle de Veículo") && rival && rival->HasVehicle() && rival->GetMechanics().empty());
    CHECK(sc.FindGameObject("Checkpoint 10") && sc.FindGameObject("Corrida") && sc.FindGameObject("Câmera do jogador"));
    { UILayout hud; std::string err; std::ifstream f("Assets/Telas/corrida_hud.vui"); std::stringstream t; t << f.rdbuf();
      CHECK(hud.LoadFromString(t.str(), err) && hud.Find("Tempo") >= 0 && hud.Find("Mapa") >= 0 && hud.Find("Contagem") >= 0); }
    Input input; ScriptServices sv; sv.input = &input;
    int scriptErrors = 0;
    sv.onError = [&](const std::string& m) { ++scriptErrors; std::cout << "    erro: " << m << "\n"; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
    auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << err << "\n"; return ok; };
    scripts.ResetGameData(); scripts.Start(); step(2);
    CHECK(lua("assert(#Game.data.rota > 100 and Game.data.agua > 0 and not Game.data.largada)"));
    step(60 * 4);                                                                   // contagem 3-2-1
    CHECK(lua("assert(Game.data.largada == true)"));
#ifdef VERTEX_USE_JOLT
    const Vector3 c0 = carro->GetWorldPosition(), r0 = rival->GetWorldPosition();
    key(SDL_SCANCODE_W, true); step(60 * 4); key(SDL_SCANCODE_W, false);
    const float andouCarro = (carro->GetWorldPosition() - c0).Length(), andouRival = (rival->GetWorldPosition() - r0).Length();
    std::cout << "    carro andou " << andouCarro << " m, rival " << andouRival << " m, " << carro->GetVehicle().speed << " km/h\n";
    CHECK(andouCarro > 25.0f && andouRival > 25.0f);
    // continua em cima da pista: perto da rota e na altura dela (nao atravessou o asfalto nem saiu voando)
    CHECK(lua("local function perto(o) local p = o.position local m = 1e9 local dy = 0 "
              "for _, q in ipairs(Game.data.rota) do local d = (q.x - p.x)^2 + (q.z - p.z)^2 if d < m then m = d dy = p.y - q.y end end "
              "return math.sqrt(m) < 9 and dy > -1.0 and dy < 2.5 end "
              "assert(perto(Scene.Find('Carro')) and perto(Scene.Find('Rival 1')))"));
    step(60 * 20);                                                                  // a IA segue a rota (nao fica presa na grade)
    const float rivalLonge = (rival->GetWorldPosition() - r0).Length();
    std::cout << "    rival depois de 24 s: " << rivalLonge << " m da largada\n";
    CHECK(rivalLonge > 120.0f);
    CHECK(lua("local p = Scene.Find('Rival 1').position local m = 1e9 for _, q in ipairs(Game.data.rota) do m = math.min(m, (q.x - p.x)^2 + (q.z - p.z)^2) end assert(math.sqrt(m) < 9)"));
#endif
    CHECK(scriptErrors == 0);
    scripts.Stop();
    { AudioSystem audio; CHECK(audio.GetLoopCount() == 0); audio.StopLoop(12345); audio.SetLoopPitch(-1, 1.0f); }   // API de loop sem som: nao quebra
    std::cout << "37 jogo de corrida (cena, scripts, carro e IA) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 38. Ceu fisico (sol pela hora), SH da luz do ceu, LOD (malha simplificada), arquivo e Lua
    const int before = fails;
    SkySettings sky; sky.mode = SkyMode::Physical; sky.sunMaxElevation = 60.0f; sky.sunAzimuth = 0.0f;
    sky.timeOfDay = 12.0f; const SunState noon = SkyModel::ComputeSun(sky);
    CHECK(std::fabs(noon.elevation - 60.0f) < 0.5f && !noon.night && noon.intensity > 2.0f && std::fabs(noon.direction.Length() - 1.0f) < 1e-3f);
    sky.timeOfDay = 6.0f; CHECK(std::fabs(SkyModel::ComputeSun(sky).elevation) < 0.5f);
    sky.timeOfDay = 18.0f; const SunState dusk = SkyModel::ComputeSun(sky);
    sky.timeOfDay = 17.4f; const SunState lowSun = SkyModel::ComputeSun(sky);
    CHECK(lowSun.color.z / lowSun.color.x < noon.color.z / noon.color.x * 0.8f);                  // fim da tarde: mais laranja
    CHECK(dusk.intensity < noon.intensity * 0.6f);
    sky.timeOfDay = 0.0f; const SunState night = SkyModel::ComputeSun(sky);
    CHECK(night.night && night.intensity < 0.3f && night.direction.y < 0.0f);                      // lua, de cima
    sky.timeOfDay = 9.0f; const Vector3 morning = SkyModel::SunToward(sky);
    sky.sunAzimuth = 90.0f; const Vector3 turned = SkyModel::SunToward(sky);
    CHECK(std::fabs(morning.y - turned.y) < 1e-4f && (morning - turned).Length() > 0.5f);           // girar o caminho nao muda a altura
    { // SH: ceu todo branco = luz 1 em qualquer direcao; ceu claro em cima = mais luz de cima
      std::vector<float> white(64 * 32 * 4, 1.0f); Vector3 sh[9];
      SkyModel::ProjectEquirect(white.data(), 64, 32, false, sh); SkyModel::RadianceToIrradiance(sh);
      const Vector3 a = SkyModel::EvaluateSH(sh, Vector3(0, 1, 0)), b = SkyModel::EvaluateSH(sh, Vector3(1, 0, 0)), c = SkyModel::EvaluateSH(sh, Vector3(0, 0, -1));
      CHECK(std::fabs(a.x - 1.0f) < 0.03f && std::fabs(b.y - 1.0f) < 0.03f && std::fabs(c.z - 1.0f) < 0.03f);
      std::vector<float> top(64 * 32 * 4, 0.0f);
      for (int y = 16; y < 32; ++y) for (int x = 0; x < 64; ++x) { float* p = &top[(y * 64 + x) * 4]; p[0] = 0.2f; p[1] = 0.4f; p[2] = 1.0f; }   // linha de baixo = embaixo
      SkyModel::ProjectEquirect(top.data(), 64, 32, false, sh); SkyModel::RadianceToIrradiance(sh);
      const Vector3 up = SkyModel::EvaluateSH(sh, Vector3(0, 1, 0)), down = SkyModel::EvaluateSH(sh, Vector3(0, -1, 0));
      CHECK(up.z > 0.7f && down.z < 0.15f && up.z > up.x);
      Vector3 mix[9]; Vector3 zero[9]; SkyModel::LerpSH(zero, sh, 0.5f, mix);
      CHECK(std::fabs(SkyModel::EvaluateSH(mix, Vector3(0, 1, 0)).z - up.z * 0.5f) < 0.02f);
    }
    { // tempo passando e o sol seguindo
      Scene sc; sc.GetSky() = SkySettings(); sc.GetSky().mode = SkyMode::Physical; sc.GetSky().timeOfDay = 10.0f; sc.GetSky().timeSpeed = 60.0f;
      sc.Update(1.0f);
      CHECK(std::fabs(sc.GetSky().timeOfDay - 11.0f) < 1e-3f);
      SkySettings expected = sc.GetSky(); const SunState sun = SkyModel::ComputeSun(expected);
      CHECK((sc.GetDirectionalLight().GetDirection() - sun.direction).Length() < 1e-3f && std::fabs(sc.GetDirectionalLight().GetIntensity() - sun.intensity) < 1e-3f);
      sc.GetSky().drivesSun = false; sc.GetDirectionalLight().SetIntensity(7.0f); sc.GetSky().timeSpeed = 0.0f; sc.Update(0.1f);
      CHECK(std::fabs(sc.GetDirectionalLight().GetIntensity() - 7.0f) < 1e-4f);
      sc.GetSky().timeOfDay = 23.5f; sc.GetSky().timeSpeed = 120.0f; sc.GetSky().drivesSun = true; sc.Update(0.5f);
      CHECK(std::fabs(sc.GetSky().timeOfDay - 0.5f) < 1e-3f);                                            // passa da meia-noite
    }
    { // LOD: malha simplificada
      const Mesh sphere = Mesh::CreateSphere(48, 24);
      const size_t full = sphere.GetIndices().size() / 3;
      const Mesh half = MeshSimplify::Simplify(sphere, 0.5f), low = MeshSimplify::Simplify(sphere, 0.15f);
      const size_t h = half.GetIndices().size() / 3, l = low.GetIndices().size() / 3;
      std::cout << "    LOD: " << full << " -> " << h << " -> " << l << " triangulos\n";
      CHECK(h < full * 0.75 && h > full * 0.25 && l < h && l >= 4);
      bool valid = true; float maxR = 0.0f;
      for (unsigned int i : low.GetIndices()) valid = valid && i < low.GetVertices().size();
      for (const auto& v : low.GetVertices()) maxR = std::max(maxR, v.position.Length());
      CHECK(valid && maxR < 1.05f && maxR > 0.6f);                                                      // continua do mesmo tamanho
      CHECK(MeshSimplify::Simplify(sphere, 1.0f).GetIndices().size() == sphere.GetIndices().size());
      const Mesh cube = Mesh::CreateCube();
      CHECK(MeshSimplify::Simplify(cube, 0.5f).GetIndices().size() == cube.GetIndices().size());           // pequena demais: fica igual
    }
    { // arquivo: ceu fisico, SSAO, sonda de luz com SH, LOD e impostor
      struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      Scene a; SkySettings& s2 = a.GetSky(); s2.mode = SkyMode::Physical; s2.timeOfDay = 17.25f; s2.timeSpeed = 2.0f; s2.turbidity = 4.0f; s2.clouds = 0.6f;
      s2.sunAzimuth = 33.0f; s2.ambientFromSky = true; s2.skyLight = 1.4f; s2.stars = false;
      a.GetPostProcess().ssao = true; a.GetPostProcess().ssaoRadius = 1.5f; a.GetPostProcess().ssaoIntensity = 1.2f;
      GameObject& p = a.CreateGameObject("Sonda"); LightProbe probe; probe.radius = 7.0f; probe.baked = true; probe.sh[0] = Vector3(0.5f, 0.6f, 0.7f); probe.sh[4] = Vector3(-0.1f, 0.2f, 0.0f); p.SetLightProbe(probe);
      GameObject& m = a.CreateGameObject("Pedra"); m.SetPrimitive(MeshSource::Sphere()); m.GetLod().enabled = true; m.GetLod().distance1 = 12.0f; m.GetLod().cullDistance = 300.0f;
      GameObject& tObj = a.CreateGameObject("T"); Terrain& ter = tObj.AddTerrain(17, 16.0f, 2.0f); ter.AddFoliageType(Terrain::FoliageShape::Tree); ter.foliageTypes[0].impostorDistance = 55.0f;
      a.ApplySkyTime();   // como o editor faz: o sol ja na hora
      const std::string text = SceneSerializer::SaveSceneToString(a);
      Scene b; CHECK(SceneSerializer::LoadSceneFromString(b, text, na, "teste"));
      const SkySettings& r = b.GetSky();
      CHECK(r.mode == SkyMode::Physical && std::fabs(r.timeOfDay - 17.25f) < 1e-4f && std::fabs(r.timeSpeed - 2.0f) < 1e-4f && std::fabs(r.turbidity - 4.0f) < 1e-4f &&
            std::fabs(r.clouds - 0.6f) < 1e-4f && std::fabs(r.sunAzimuth - 33.0f) < 1e-4f && r.ambientFromSky && std::fabs(r.skyLight - 1.4f) < 1e-4f && !r.stars);
      CHECK(b.GetPostProcess().ssao && std::fabs(b.GetPostProcess().ssaoRadius - 1.5f) < 1e-4f && std::fabs(b.GetPostProcess().ssaoIntensity - 1.2f) < 1e-4f);
      const GameObject* pb = b.FindGameObject("Sonda");
      CHECK(pb && pb->HasLightProbe() && pb->GetLightProbe().baked && std::fabs(pb->GetLightProbe().radius - 7.0f) < 1e-4f &&
            (pb->GetLightProbe().sh[4] - Vector3(-0.1f, 0.2f, 0.0f)).Length() < 1e-4f);
      const GameObject* mb = b.FindGameObject("Pedra");
      CHECK(mb && mb->GetLod().enabled && std::fabs(mb->GetLod().distance1 - 12.0f) < 1e-4f && std::fabs(mb->GetLod().cullDistance - 300.0f) < 1e-4f);
      CHECK(b.FindGameObject("T")->GetTerrain().foliageTypes[0].impostorDistance == 55.0f);
      CHECK(SceneSerializer::SaveSceneToString(b) == text);
      // o sol foi posto na hora ao abrir
      const SunState expect = SkyModel::ComputeSun(r);
      CHECK((b.GetDirectionalLight().GetDirection() - expect.direction).Length() < 1e-3f);
      // cena antiga: nada disso ligado
      Scene c; CHECK(SceneSerializer::LoadSceneFromString(c, R"({"format":"vertex-scene","version":1,"environment":{"sky":{"mode":"gradient"}},"objects":[]})", na, "antiga"));
      CHECK(!c.GetSky().ambientFromSky && !c.GetPostProcess().ssao && c.GetSky().mode == SkyMode::Gradient);
    }
    { // Lua: hora do dia
      Scene sc; sc.GetSky().mode = SkyMode::Physical; Input input; ScriptServices sv; sv.input = &input; int errors = 0;
      sv.onError = [&](const std::string& msg) { ++errors; std::cout << "    erro: " << msg << "\n"; };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv)); scripts.Start();
      std::string err;
      CHECK(scripts.RunString("Scene.SetTimeOfDay(25.5); assert(math.abs(Scene.GetTimeOfDay() - 1.5) < 1e-4); assert(Scene.IsNight())", "t", err));
      if (!err.empty()) std::cout << err << "\n";
      CHECK(scripts.RunString("Scene.SetTimeOfDay(13); assert(not Scene.IsNight()); Scene.SetClouds(2); Scene.SetTimeSpeed(3)", "t", err));
      CHECK(sc.GetSky().clouds == 1.0f && sc.GetSky().timeSpeed == 3.0f && sc.GetDirectionalLight().GetDirection().y < -0.5f && errors == 0);
      scripts.Stop();
    }
    std::cout << "38 ceu fisico, luz do ceu (SH), LOD, sondas e impostores no arquivo " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 39. Reacoes: Quando <evento de outro objeto / perto / tempo / comecar> -> Fazer...; recarga no Play; arquivo; sugestoes
    const int before = fails;
    Scene sc;
    GameObject& porta = sc.CreateGameObject("Porta");
    porta.SetPrimitive(MeshSource::Cube());
    porta.GetMechanics().push_back(Mechanic::Make("Porta", "Assets/Mechanics/Porta.lua"));
    porta.GetMechanics()[0].params["abrirAoInteragir"] = false;
    GameObject& luz = sc.CreateGameObject("Luz da sala");
    luz.SetActive(false);
    GameObject& placa = sc.CreateGameObject("Placa");
    placa.GetTransform().position = Vector3(20, 0, 0);
    GameObject& jogador = sc.CreateGameObject("Jogador");
    jogador.GetTransform().position = Vector3(0, 0, 0);
    GameObject& relogio = sc.CreateGameObject("Relogio");

    // Na lampada (desligada!) nao: reacoes de objetos desligados nao rodam. Ficam no "Painel" ligado.
    GameObject& painel = sc.CreateGameObject("Painel");
    Reaction acende;
    acende.when = "event.world";
    acende.values = { { "objeto", "Porta" }, { "evento", "Abriu" } };
    acende.steps.push_back({ "action.setActive", { { "objeto", "Luz da sala" }, { "ligado", "true" } } });
    acende.steps.push_back({ "action.addData", { { "chave", "aberturas" }, { "quantidade", "1" } } });
    acende.steps.push_back({ "action.message", { { "texto", "A luz acendeu" }, { "segundos", "1" } } });
    painel.GetReactions().push_back(acende);
    Reaction primeira = acende;   // so uma vez
    primeira.steps = { { "action.addData", { { "chave", "primeira" }, { "quantidade", "1" } } } };
    primeira.once = true;
    painel.GetReactions().push_back(primeira);

    Reaction perto;
    perto.when = "event.near";
    perto.values = { { "quem", "Jogador" }, { "distancia", "3" } };
    perto.steps = { { "action.addData", { { "chave", "chegou" }, { "quantidade", "1" } } } };
    placa.GetReactions().push_back(perto);

    Reaction tique;
    tique.when = "event.timer";
    tique.values = { { "segundos", "0.5" } };
    tique.steps = { { "action.addData", { { "chave", "tiques" }, { "quantidade", "1" } } } };
    relogio.GetReactions().push_back(tique);
    Reaction espera;
    espera.when = "event.start";
    espera.steps = { { "flow.wait", { { "segundos", "1" } } }, { "action.setData", { { "chave", "esperou" }, { "valor", "1" } } } };
    relogio.GetReactions().push_back(espera);

    // Um objeto com script E reacoes: os dois rodam.
    relogio.SetScript("Assets/Scripts/Moeda.lua");

    Input input; ScriptServices sv; sv.input = &input; int errors = 0;
    sv.onError = [&](const std::string& m) { ++errors; std::cout << "    erro: " << m << "\n"; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); } };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << "    " << err << "\n"; return ok; };
    scripts.ResetGameData(); scripts.Start(); step(2);
    CHECK(!luz.IsActive());
    CHECK(lua("Scene.Find('Porta'):Send('Abrir')"));
    step(2);
    CHECK(luz.IsActive());
    CHECK(lua("assert(Game.data.aberturas == 1 and Game.data.primeira == 1)"));
    CHECK(lua("Scene.Find('Porta'):Send('Fechar')")); step(50);
    CHECK(lua("Scene.Find('Porta'):Send('Abrir')")); step(2);
    CHECK(lua("assert(Game.data.aberturas == 2 and Game.data.primeira == 1, 'aberturas ' .. tostring(Game.data.aberturas))"));   // so uma vez
    CHECK(lua("assert(Game.data.chegou == nil)"));
    jogador.GetTransform().position = Vector3(18.5f, 0, 0); step(2);
    CHECK(lua("assert(Game.data.chegou == 1)"));
    step(5); CHECK(lua("assert(Game.data.chegou == 1)"));                                // nao repete enquanto esta perto
    jogador.GetTransform().position = Vector3(0, 0, 0); step(2);
    jogador.GetTransform().position = Vector3(20, 0, 1); step(2);
    CHECK(lua("assert(Game.data.chegou == 2)"));                                         // saiu e voltou
    step(60);
    CHECK(lua("assert(Game.data.esperou == 1 and Game.data.tiques >= 4, 'tiques ' .. tostring(Game.data.tiques))"));
    CHECK(std::fabs(relogio.GetTransform().rotation.y) > 0.01f);                          // o script Girar tambem roda
    // Mudar a reacao no meio do Play: recarrega (agora soma 10).
    placa.GetReactions()[0].steps[0].values["quantidade"] = "10";
    jogador.GetTransform().position = Vector3(0, 0, 0); step(3);
    jogador.GetTransform().position = Vector3(20, 0, 0); step(3);
    CHECK(lua("assert(Game.data.chegou == 12, 'chegou ' .. tostring(Game.data.chegou))"));
    // Reacao quebrada: avisa uma vez e o resto segue.
    const int errorsBefore = errors;
    Reaction quebrada; quebrada.when = "event.start"; quebrada.steps = { { "action.naoExiste", {} } };
    jogador.GetReactions().push_back(quebrada);
    step(3);
    CHECK(errors == errorsBefore + 1);
    jogador.GetReactions().clear();
    CHECK(errors == errorsBefore + 1);
    scripts.Stop();

    // Arquivo
    {
      struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      relogio.GetTransform().rotation = Vector3(0, 0, 0);   // girou no Play (graus quebrados nao voltam iguais)
      const std::string text = SceneSerializer::SaveSceneToString(sc);
      Scene b; CHECK(SceneSerializer::LoadSceneFromString(b, text, na, "teste"));
      const GameObject* pb = b.FindGameObject("Painel");
      CHECK(pb && pb->GetReactions().size() == 2 && pb->GetReactions()[0] == painel.GetReactions()[0] && pb->GetReactions()[1].once);
      CHECK(b.FindGameObject("Relogio")->GetReactions()[1].steps[0].type == "flow.wait");
      const std::string again = SceneSerializer::SaveSceneToString(b);
      CHECK(again == text);
    }
    // Viram script visual, com descricao e sugestoes
    {
      const VisualGraph g = Reactions::ToGraph(painel.GetReactions());
      CHECK(g.nodes.size() == 1 + 3 + 1 + 1 + 1 && g.links.size() == 3 + 2);   // 2a: evento, so uma vez, passo
      const CompileResult c = CompileToLua(g, "Teste");
      CHECK(c.ok && c.lua.find("OnWorldEvent") != std::string::npos);
      CHECK(Reactions::Describe(acende) == "Quando Porta: Abriu" && Reactions::Describe(primeira) == "Quando Porta: Abriu (só uma vez)");
      CHECK(Reactions::Describe(acende.steps[0]) == "Ligar Luz da sala");
      std::vector<MechanicInfo> library(1); library[0].name = "Porta"; library[0].events = { "Abriu", "Fechou", "Tentou abrir trancada" };
      GameObject& lamp = sc.CreateGameObject("Lampada"); lamp.SetLight(Light());
      const auto suggestions = Reactions::Suggest(porta, sc, library);
      bool lampSuggested = false, lockedSuggested = false;
      for (const auto& sgt : suggestions) { lampSuggested |= sgt.label.find("Lampada") != std::string::npos; lockedSuggested |= sgt.reaction.values.count("evento") && sgt.reaction.values.at("evento") == "Tentou abrir trancada"; }
      CHECK(suggestions.size() >= 4 && lampSuggested && lockedSuggested);
      for (const auto& sgt : suggestions) { std::string lc, er; CHECK(Reactions::Compile({ sgt.reaction }, lc, er)); }
      CHECK(Reactions::FindPlayerName(sc) == "Jogador");
    }
    std::cout << "39 reacoes (quando outro objeto avisa, perto, tempo, esperar, so uma vez, recarga, arquivo, sugestoes) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 40. Linha do Tempo: curvas, quadros, alvos, gatilhos, reproducao no jogo (eventos, Terminou, repetir), Lua, Reacoes, arquivo
    const int before = fails;
    CHECK(Easing::Apply(Ease::Smooth, 0.0f) == 0.0f && Easing::Apply(Ease::Smooth, 1.0f) == 1.0f && std::fabs(Easing::Apply(Ease::Smooth, 0.5f) - 0.5f) < 1e-5f);
    CHECK(Easing::Apply(Ease::In, 0.5f) < 0.5f && Easing::Apply(Ease::Out, 0.5f) > 0.5f && Easing::Apply(Ease::Step, 0.99f) == 0.0f);
    CHECK(std::fabs(Easing::Apply(Ease::Bounce, 1.0f) - 1.0f) < 1e-4f && Easing::Apply(Ease::Back, 0.8f) > 1.0f);
    bool idsOk = true;
    for (int e = 0; e < static_cast<int>(Ease::Count); ++e) idsOk = idsOk && Easing::FromId(Easing::Id(static_cast<Ease>(e))) == static_cast<Ease>(e);
    CHECK(idsOk);

    TimelineTrack track; track.property = TimelineProperty::Position;
    track.SetKey(2.0f, Vector3(0, 4, 0)); track.SetKey(0.0f, Vector3(0, 0, 0)); track.keys[0].ease = Ease::Linear;
    CHECK(track.keys.size() == 2 && track.keys[0].time == 0.0f);
    CHECK(track.SetKey(2.0005f, Vector3(0, 6, 0)) == 1 && track.keys.size() == 2 && track.keys[1].value.y == 6.0f);   // troca o da mesma hora
    Vector3 v; CHECK(TimelineEval::Sample(track, 1.0f, v) && std::fabs(v.y - 3.0f) < 1e-4f);
    CHECK(TimelineEval::Sample(track, -1.0f, v) && v.y == 0.0f && TimelineEval::Sample(track, 9.0f, v) && v.y == 6.0f);
    TimelineTrack toggle; toggle.property = TimelineProperty::Active; toggle.SetKey(0, Vector3(0, 0, 0)); toggle.SetKey(1, Vector3(1, 0, 0));
    CHECK(TimelineEval::Sample(toggle, 0.99f, v) && v.x == 0.0f && TimelineEval::Sample(toggle, 1.0f, v) && v.x == 1.0f);

    Scene sc;
    GameObject& elevador = sc.CreateGameObject("Elevador");
    GameObject& tampa = sc.CreateGameObject("Tampa"); tampa.SetParent(&elevador);
    GameObject& lampada = sc.CreateGameObject("Lampada"); lampada.SetLight(Light()); lampada.GetLight().intensity = 0.0f;
    GameObject& outra = sc.CreateGameObject("Tampa");   // mesmo nome fora do elevador: o filho ganha
    CHECK(TimelineEval::ResolveTarget(sc, elevador, "Tampa") == &tampa && TimelineEval::ResolveTarget(sc, elevador, "") == &elevador &&
          TimelineEval::ResolveTarget(sc, elevador, "Lampada") == &lampada);
    (void)outra;

    Timeline sobe; sobe.name = "Subir"; sobe.length = 1.0f; sobe.playOnStart = true;
    TimelineTrack& pos = sobe.GetOrAddTrack("", TimelineProperty::Position);
    pos.SetKey(0, Vector3(0, 0, 0), "", Ease::Linear); pos.SetKey(1, Vector3(0, 3, 0));
    TimelineTrack& rot = sobe.GetOrAddTrack("Tampa", TimelineProperty::Rotation); rot.SetKey(0, Vector3(0, 0, 0), "", Ease::Linear); rot.SetKey(1, Vector3(0, 90, 0));
    TimelineTrack& luzT = sobe.GetOrAddTrack("Lampada", TimelineProperty::LightIntensity); luzT.SetKey(0.5f, Vector3(0, 0, 0)); luzT.SetKey(1.0f, Vector3(8, 0, 0));
    TimelineTrack& cam = sobe.GetOrAddTrack("", TimelineProperty::CameraFov); cam.SetKey(0, Vector3(60, 0, 0)); cam.SetKey(1, Vector3(40, 0, 0));
    TimelineTrack& ev = sobe.GetOrAddTrack("", TimelineProperty::Event); ev.SetKey(0.0f, Vector3(), "Começou"); ev.SetKey(0.5f, Vector3(), "Meio");
    TimelineTrack& som = sobe.GetOrAddTrack("", TimelineProperty::Sound); som.SetKey(0.25f, Vector3(1, 0, 0), "Assets/Sounds/pneu.wav");
    elevador.GetTimelines().push_back(sobe);

    std::vector<TimelineEval::Trigger> tr;
    TimelineEval::Triggers(sobe, -1.0f, 0.5f, tr);
    CHECK(tr.size() == 3 && tr[0].key->text == "Começou" && tr[2].key->text == "Meio");
    tr.clear(); TimelineEval::Triggers(sobe, 0.5f, 1.0f, tr); CHECK(tr.empty());
    TimelineEval::Apply(sc, elevador, sobe, 0.5f);
    CHECK(std::fabs(elevador.GetTransform().position.y - 1.5f) < 1e-4f && std::fabs(tampa.GetTransform().rotation.y - 0.785398f) < 1e-3f);
    elevador.GetTransform().position = Vector3(0, 0, 0); tampa.GetTransform().rotation = Vector3(0, 0, 0);

    Timeline pisca; pisca.name = "Piscar"; pisca.length = 0.4f; pisca.loop = true;
    TimelineTrack& at = pisca.GetOrAddTrack("Lampada", TimelineProperty::Active); at.SetKey(0, Vector3(1, 0, 0)); at.SetKey(0.2f, Vector3(0, 0, 0));
    pisca.GetOrAddTrack("", TimelineProperty::Event).SetKey(0.1f, Vector3(), "Piscou");
    elevador.GetTimelines().push_back(pisca);

    // Quem ouve: reacoes no "Painel"
    GameObject& painel = sc.CreateGameObject("Painel");
    auto ouvir = [&](const std::string& evento, const std::string& chave) {
      Reaction r; r.when = "event.world"; r.values = { { "objeto", "Elevador" }, { "evento", evento } };
      r.steps = { { "action.addData", { { "chave", chave }, { "quantidade", "1" } } } };
      painel.GetReactions().push_back(r);
    };
    ouvir("Começou", "comecou"); ouvir("Meio", "meio"); ouvir("Terminou", "fim"); ouvir("Piscou", "piscou");

    Input input; ScriptServices sv; sv.input = &input; int errors = 0;
    sv.onError = [&](const std::string& m) { ++errors; std::cout << "    erro: " << m << "\n"; };
    ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
    auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); } };
    auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << "    " << err << "\n"; return ok; };
    scripts.ResetGameData(); scripts.Start();
    step(1);
    CHECK(lua("assert(Game.data.comecou == 1 and Game.data.meio == nil)"));
    step(30);
    CHECK(lua("assert(Game.data.meio == 1 and Game.data.fim == nil)"));
    CHECK(lua("assert(Scene.Find('Elevador'):IsTimelinePlaying('Subir'))"));
    step(40);
    CHECK(std::fabs(elevador.GetTransform().position.y - 3.0f) < 1e-4f && std::fabs(lampada.GetLight().intensity - 8.0f) < 1e-3f);
    CHECK(std::fabs(sc.GetCamera().GetFOV() - 40.0f) < 0.01f);
    CHECK(lua("assert(Game.data.fim == 1 and not Scene.Find('Elevador'):IsTimelinePlaying('Subir'))"));
    // Lua: tocar a que repete por 1 s -> pisca 2 ou 3 vezes; parar; descer pela hora.
    CHECK(lua("Scene.Find('Elevador'):PlayTimeline('Piscar')"));
    step(60);
    CHECK(lua("assert(Game.data.piscou >= 2 and Game.data.piscou <= 3, 'piscou ' .. tostring(Game.data.piscou))"));
    CHECK(lua("Scene.Find('Elevador'):StopTimeline('Piscar'); assert(not Scene.Find('Elevador'):IsTimelinePlaying('Piscar'))"));
    CHECK(lua("Scene.Find('Elevador'):SetTimelineTime('Subir', 0.5)"));
    CHECK(std::fabs(elevador.GetTransform().position.y - 1.5f) < 1e-4f);
    CHECK(lua("Scene.Find('Elevador'):PlayTimeline()"));   // sem nome = a primeira
    step(2);
    CHECK(elevador.GetTransform().position.y < 0.2f && lua("assert(Game.data.comecou == 2)"));
    CHECK(!lua("Scene.Find('Elevador'):PlayTimeline('Nao existe')"));
    // Reacao com o passo "Tocar linha do tempo"
    Reaction toca; toca.when = "event.key"; toca.values = { { "tecla", "T" } };
    toca.steps = { { "action.timeline", { { "objeto", "Elevador" }, { "nome", "Subir" } } } };
    std::string luaCode, err; CHECK(Reactions::Compile({ toca }, luaCode, err) && luaCode.find("PlayTimeline") != std::string::npos);
    CHECK(Reactions::Describe(toca.steps[0]) == "Tocar \"Subir\" de Elevador");
    CHECK(errors == 0);   // o "Nao existe" volta como erro do RunString
    scripts.Stop();

    // Arquivo
    {
      struct NoAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } na;
      elevador.GetTransform().position = Vector3(0, 0, 0); tampa.GetTransform().rotation = Vector3(0, 0, 0);
      elevador.GetTimelines()[0].tracks[0].keys[1].ease = Ease::Bounce;
      const std::string text = SceneSerializer::SaveSceneToString(sc);
      Scene b; CHECK(SceneSerializer::LoadSceneFromString(b, text, na, "teste"));
      const GameObject* eb = b.FindGameObject("Elevador");
      CHECK(eb && eb->GetTimelines().size() == 2 && eb->GetTimelines()[0] == elevador.GetTimelines()[0] && eb->GetTimelines()[1] == elevador.GetTimelines()[1]);
      CHECK(eb->GetTimelines()[0].tracks[0].keys[1].ease == Ease::Bounce && eb->GetTimelines()[1].loop && eb->GetTimelines()[0].playOnStart);
    }
    std::cout << "40 linha do tempo (curvas, alvos, eventos, Terminou, repetir, Lua, reacoes, arquivo) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 41. Movimento suave: passos, juntos, esperar, depois, repetir, vai-e-volta, parar, alvo destruido; Lua Suave; blocos; reacoes; mecanica
    const int before = fails;
    Scene sc;
    GameObject& caixa = sc.CreateGameObject("Caixa");
    TweenPlayer player;
    {
      Tween& t = player.Create();
      TweenStep mover; mover.object = caixa.GetId(); mover.property = TimelineProperty::Position; mover.to = Vector3(0, 4, 0); mover.duration = 1.0f; mover.ease = Ease::Linear;
      TweenStep girar = mover; girar.property = TimelineProperty::Rotation; girar.to = Vector3(0, 90, 0);
      t.groups.push_back({ { mover, girar } });                                   // juntos
      TweenStep espera; espera.kind = TweenStep::Kind::Wait; espera.duration = 0.5f;
      t.groups.push_back({ { espera } });
      int chamadas = 0;
      TweenStep fim; fim.kind = TweenStep::Kind::Call; fim.call = [&chamadas]() { ++chamadas; };
      t.groups.push_back({ { fim } });
      TweenStep volta = mover; volta.to = Vector3(0, -1, 0); volta.relative = true; volta.duration = 0.5f;
      t.groups.push_back({ { volta } });
      player.Update(sc, 0.5f, 0.5f);
      CHECK(std::fabs(caixa.GetTransform().position.y - 2.0f) < 1e-4f && std::fabs(caixa.GetTransform().rotation.y - 0.785398f) < 1e-3f);
      player.Update(sc, 0.75f, 0.75f);                                             // 1.25 s: na espera
      CHECK(std::fabs(caixa.GetTransform().position.y - 4.0f) < 1e-4f && chamadas == 0);
      player.Update(sc, 0.5f, 0.5f);                                               // 1.75 s: chamou e anda 0.25 da volta
      CHECK(chamadas == 1 && std::fabs(caixa.GetTransform().position.y - 3.5f) < 1e-3f);
      player.Update(sc, 1.0f, 1.0f);
      CHECK(std::fabs(caixa.GetTransform().position.y - 3.0f) < 1e-4f && player.ActiveCount() == 0);
    }
    {
      caixa.GetTransform().position = Vector3(0, 0, 0);
      Tween& t = player.Create(); t.pingPong = true; t.loops = 1;                  // ida, volta, ida, volta
      TweenStep a; a.object = caixa.GetId(); a.to = Vector3(2, 0, 0); a.duration = 1.0f; a.ease = Ease::Linear;
      t.groups.push_back({ { a } });
      player.Update(sc, 1.0f, 1.0f); CHECK(std::fabs(caixa.GetTransform().position.x - 2.0f) < 1e-4f);
      player.Update(sc, 0.5f, 0.5f); CHECK(std::fabs(caixa.GetTransform().position.x - 1.0f) < 1e-4f);
      player.Update(sc, 0.5f, 0.5f); CHECK(std::fabs(caixa.GetTransform().position.x) < 1e-4f && player.ActiveCount() == 1);
      player.Update(sc, 2.0f, 2.0f); CHECK(std::fabs(caixa.GetTransform().position.x) < 1e-4f && player.ActiveCount() == 0);
      Tween& u = player.Create(); u.loops = -1; u.groups.push_back({ { a } });
      player.Update(sc, 3.5f, 3.5f); CHECK(player.ActiveCount() == 1);             // sempre
      player.StopObject(caixa.GetId()); player.Update(sc, 0.1f, 0.1f); CHECK(player.ActiveCount() == 0);
      GameObject& some = sc.CreateGameObject("Some");
      Tween& w = player.Create(); TweenStep b = a; b.object = some.GetId(); w.groups.push_back({ { b } });
      player.Update(sc, 0.2f, 0.2f);
      sc.DestroyGameObject(&some);
      player.Update(sc, 0.2f, 0.2f); player.Update(sc, 1.0f, 1.0f);              // alvo sumiu: nao trava
      CHECK(player.ActiveCount() == 0);
    }
    { // Lua
      caixa.GetTransform().position = Vector3(0, 0, 0); caixa.GetTransform().rotation = Vector3(0, 0, 0); caixa.GetTransform().scale = Vector3(1, 1, 1);
      GameObject& plataforma = sc.CreateGameObject("Plataforma");
      plataforma.GetMechanics().push_back(Mechanic::Make("Movimento contínuo", "Assets/Mechanics/MovimentoContinuo.lua"));
      plataforma.GetMechanics()[0].params["tempo"] = 1.0f;
      plataforma.GetMechanics()[0].params["pausa"] = 0.0f;
      plataforma.GetMechanics()[0].params["curva"] = std::string("linear");
      GameObject& ouvinte = sc.CreateGameObject("Ouvinte");
      Reaction chegou; chegou.when = "event.world"; chegou.values = { { "objeto", "Plataforma" }, { "evento", "Chegou ao fim" } };
      chegou.steps = { { "action.addData", { { "chave", "chegou" }, { "quantidade", "1" } } } };
      ouvinte.GetReactions().push_back(chegou);
      Reaction sobe; sobe.when = "event.start";
      sobe.steps = { { "action.tweenMove", { { "objeto", "Ouvinte" }, { "destino", "0,2,0" }, { "segundos", "1" }, { "curva", "linear" }, { "relativo", "true" } } },
                     { "action.setData", { { "chave", "subiu" }, { "valor", "1" } } } };
      ouvinte.GetReactions().push_back(sobe);

      Input input; ScriptServices sv; sv.input = &input; int errors = 0;
      sv.onError = [&](const std::string& m) { ++errors; std::cout << "    erro: " << m << "\n"; };
      ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
      auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); } };
      auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << "    " << err << "\n"; return ok; };
      scripts.ResetGameData(); scripts.Start(); step(1);
      CHECK(lua("m = Suave(Scene.Find('Caixa')):Mover(Vec3(0, 4, 0), 1):Curva('linear'):Junto():Girar(Vec3(0, 90, 0), 1)"
                ":Depois(function() Game.data.fim = (Game.data.fim or 0) + 1 end):Escalar(2, 0.5):Curva('voltar')"));
      step(30);
      CHECK(std::fabs(caixa.GetTransform().position.y - 2.0f) < 0.1f && lua("assert(m:Rodando() and Game.data.fim == nil)"));
      step(32);
      CHECK(lua("assert(Game.data.fim == 1)") && std::fabs(caixa.GetTransform().position.y - 4.0f) < 1e-3f && std::fabs(caixa.GetTransform().rotation.y - 1.5708f) < 1e-3f);
      step(32);
      CHECK(std::fabs(caixa.GetTransform().scale.x - 2.0f) < 1e-3f && lua("assert(not m:Rodando())"));
      // Valor solto, parar, tempo real com o jogo pausado, UI e camera
      CHECK(lua("vals = {} v = Suave.Valor(0, 10, 0.5, function(x) vals[#vals + 1] = x end)"));
      step(40);
      CHECK(lua("assert(#vals > 10 and math.abs(vals[#vals] - 10) < 1e-4 and vals[1] < vals[5])"));
      CHECK(lua("p = Suave('Caixa'):MoverPor(Vec3(5, 0, 0), 2) Time.SetScale(0)"));
      step(10);
      CHECK(std::fabs(caixa.GetTransform().position.x) < 1e-4f);                   // pausado: nao anda
      CHECK(lua("q = Suave.UI('Titulo'):De(-400, 0):Mover(0, 0, 0.3):Curva('saida'):Junto():Aparecer(0.3):TempoReal()"));
      step(25);
      CHECK(lua("assert(not q:Rodando() and p:Rodando())"));                      // a da UI andou em tempo real
      CHECK(lua("Time.SetScale(1) Suave.Parar(Scene.Find('Caixa'))")); step(2);
      CHECK(lua("assert(not p:Rodando())"));
      CHECK(lua("c = Suave.Camera():Mover(Vec3(0, 10, 0), 0.2):Zoom(30, 0.2)")); step(30);
      CHECK(std::fabs(sc.GetCamera().GetPosition().y - 10.0f) < 1e-3f && std::fabs(sc.GetCamera().GetFOV() - 30.0f) < 1e-2f);
      CHECK(!lua("Suave('Caixa'):Mover(Vec3(1, 1, 1), 1):Curva('inventada')"));
      CHECK(!lua("Suave('Nao existe')"));
      CHECK(lua("a = Suave('Caixa'):Sumir(0.2)")); step(20);
      CHECK(caixa.GetMaterial().GetSurface().opacity < 0.01f && caixa.GetMaterial().GetSurface().alphaMode == AlphaMode::Blend);
      // Reacao com "Mover suave" (esperar terminar) e mecanica "Movimento contínuo"
      CHECK(std::fabs(ouvinte.GetTransform().position.y - 2.0f) < 1e-3f && lua("assert(Game.data.subiu == 1)"));
      CHECK(lua("assert(Game.data.chegou ~= nil and Game.data.chegou >= 2, 'chegou ' .. tostring(Game.data.chegou))"));
      CHECK(errors == 0);
      scripts.Stop();
    }
    {
      VisualGraph g; GraphNode e; e.id = 1; e.type = "event.start"; g.nodes.push_back(e);
      GraphNode m; m.id = 2; m.type = "action.tweenRotate"; g.nodes.push_back(m); g.links.push_back({ 1, "then", 2, "in" });
      const CompileResult c = CompileToLua(g, "T");
      CHECK(c.ok && c.lua.find("GirarPor") != std::string::npos && c.lua.find("coroutine.yield") != std::string::npos);
    }
    std::cout << "41 movimento suave (juntos, esperar, depois, repetir, vai-e-volta, Lua, UI, camera, reacoes, mecanica) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 42. Movimento: ossos humanos, IK de duas juntas, mistura andar/correr, estados automaticos, pes no degrau, olhar, Lua, arquivo
    const int before = fails;
    Model heroi;
    CHECK(GltfLoader::Load("Assets/Models/aventureiro.glb", heroi));
    CHECK(heroi.animation && heroi.animation->skeleton.joints.size() == 17 && heroi.animation->clips.size() == 6);
    if (heroi.animation) {
      const AnimationSet& set = *heroi.animation;
      // rotacoes
      const Quaternion q = Rotation::FromTo(Vector3(0, 0, 1), Vector3(1, 0, 0));
      CHECK((Rotation::Rotate(q, Vector3(0, 0, 1)) - Vector3(1, 0, 0)).Length() < 1e-5f);
      CHECK((Rotation::Rotate(Rotation::AxisAngle(Vector3(0, 1, 0), 3.14159265f / 2), Vector3(1, 0, 0)) - Vector3(0, 0, -1)).Length() < 1e-5f);
      // ossos achados pelo nome e pela hierarquia
      const HumanoidMap map = HumanoidMap::Detect(set.skeleton);
      CHECK(map.Found() == 17 && map.HasLegs() && map.HasArms() && map.HasHead());
      CHECK(map.Get(HumanBone::FootL) == set.skeleton.Find("Foot.L") && map.Get(HumanBone::UpperLegR) == set.skeleton.Find("UpperLeg.R") && map.Get(HumanBone::HandL) == set.skeleton.Find("Hand.L"));
      { // Mixamo, sem lado em ingles para os pes (pela posicao) e com dedos que nao contam
        Skeleton mix;
        auto add = [&](const char* n, int parent, Vector3 p) { Skeleton::Joint j; j.name = n; j.parent = parent; j.inverseRest = Matrix4::Translation(-p); mix.joints.push_back(j); return static_cast<int>(mix.joints.size()) - 1; };
        const int hips = add("mixamorig:Hips", -1, {0, 1, 0});
        const int sp = add("mixamorig:Spine", hips, {0, 1.1f, 0}); const int sp1 = add("mixamorig:Spine1", sp, {0, 1.2f, 0}); const int sp2 = add("mixamorig:Spine2", sp1, {0, 1.3f, 0});
        const int neck = add("mixamorig:Neck", sp2, {0, 1.5f, 0}); add("mixamorig:Head", neck, {0, 1.6f, 0});
        const int sh = add("mixamorig:LeftShoulder", sp2, {0.1f, 1.45f, 0}); const int arm = add("mixamorig:LeftArm", sh, {0.2f, 1.45f, 0});
        const int fore = add("mixamorig:LeftForeArm", arm, {0.45f, 1.45f, 0}); const int hand = add("mixamorig:LeftHand", fore, {0.7f, 1.45f, 0});
        add("mixamorig:LeftHandThumb1", hand, {0.72f, 1.45f, 0.03f});
        const int ul = add("mixamorig:LeftUpLeg", hips, {0.1f, 0.95f, 0}); const int ll = add("mixamorig:LeftLeg", ul, {0.1f, 0.5f, 0}); const int fl = add("Pe_Esq", ll, {0.1f, 0.08f, 0});
        const int ur = add("mixamorig:RightUpLeg", hips, {-0.1f, 0.95f, 0}); const int lr = add("mixamorig:RightLeg", ur, {-0.1f, 0.5f, 0}); const int fr = add("mixamorig:RightFoot", lr, {-0.1f, 0.08f, 0});
        add("mixamorig:RightToeBase", fr, {-0.1f, 0.02f, 0.1f});
        const HumanoidMap m = HumanoidMap::Detect(mix);
        CHECK(m.HasLegs() && m.Get(HumanBone::FootL) == fl && m.Get(HumanBone::LowerLegL) == ll && m.Get(HumanBone::UpperLegR) == ur && m.Get(HumanBone::FootR) == fr);
        CHECK(m.Get(HumanBone::HandL) == hand && m.Get(HumanBone::LowerArmL) == fore && m.Get(HumanBone::UpperArmL) == arm && m.Get(HumanBone::HandR) < 0);
        CHECK(m.Get(HumanBone::Hips) == hips && m.Get(HumanBone::Spine) == sp && m.Get(HumanBone::Chest) == sp2 && m.Get(HumanBone::Neck) == neck && m.HasHead());
        Model boneco; CHECK(GltfLoader::Load("Assets/Models/boneco.glb", boneco));
        if (boneco.animation) { const HumanoidMap b = HumanoidMap::Detect(boneco.animation->skeleton); CHECK(!b.HasLegs() && b.HasHead()); }   // perna de um osso so: sem IK
      }
      // nomes das animacoes: proprios, Mixamo e portugues
      { LocomotionSettings ls; CHECK(ls.AutoClips(set) == 6 && ls.clips[0] == "Idle" && ls.clips[2] == "Run" && ls.clips[4] == "Fall" && ls.clips[5] == "Land"); }
      { AnimationSet names; for (const char* n : { "Standing Idle", "Walking", "Fast Run", "Running Jump", "Falling Idle", "Hard Landing" }) { AnimationClip c; c.name = n; names.clips.push_back(c); }
        LocomotionSettings ls; ls.AutoClips(names);
        CHECK(ls.clips[0] == "Standing Idle" && ls.clips[1] == "Walking" && ls.clips[2] == "Fast Run" && ls.clips[3] == "Running Jump" && ls.clips[4] == "Falling Idle" && ls.clips[5] == "Hard Landing");
        AnimationSet pt; for (const char* n : { "Parado", "Andando", "Correndo", "Pulo" }) { AnimationClip c; c.name = n; pt.clips.push_back(c); }
        LocomotionSettings lp; CHECK(lp.AutoClips(pt) == 4 && lp.clips[3] == "Pulo" && lp.clips[4].empty()); }

      // IK de duas juntas na perna esquerda
      Animator a; a.SetData(heroi.animation, "Assets/Models/aventureiro.glb"); a.playOnStart = false; a.Update(0.0f);
      CHECK(a.GetModelMatrices().size() == 17);
      {
        std::vector<Matrix4> model = a.GetModelMatrices();
        const int ul = map.Get(HumanBone::UpperLegL), ll = map.Get(HumanBone::LowerLegL), ft = map.Get(HumanBone::FootL);
        const Vector3 hip = PoseIK::JointPosition(model, ul), knee0 = PoseIK::JointPosition(model, ll), ankle0 = PoseIK::JointPosition(model, ft);
        const Vector3 target = ankle0 + Vector3(0, 0.3f, 0.15f);
        CHECK(PoseIK::TwoBone(set.skeleton, model, ul, ll, ft, target, Vector3(0, 0, 1), 1.0f));
        const Vector3 knee = PoseIK::JointPosition(model, ll), ankle = PoseIK::JointPosition(model, ft);
        std::cout << "42 IK da perna: pe a " << (ankle - target).Length() * 1000 << " mm do alvo, joelho z=" << knee.z << "\n";
        CHECK((ankle - target).Length() < 1e-3f);
        CHECK(std::fabs((knee - hip).Length() - (knee0 - hip).Length()) < 1e-4f && std::fabs((ankle - knee).Length() - (ankle0 - knee0).Length()) < 1e-4f);  // ossos nao esticam
        CHECK(knee.z > 0.05f);                                                    // joelho dobra para a frente
        // longe demais: estica apontando para o alvo
        std::vector<Matrix4> far = a.GetModelMatrices();
        PoseIK::TwoBone(set.skeleton, far, ul, ll, ft, hip + Vector3(0, -3, 1), Vector3(0, 0, 1), 1.0f);
        const Vector3 dir = (PoseIK::JointPosition(far, ft) - hip).Normalized();
        CHECK((dir - Vector3(0, -3, 1).Normalized()).Length() < 0.02f);
        // meio peso: metade do caminho
        std::vector<Matrix4> half = a.GetModelMatrices();
        PoseIK::TwoBone(set.skeleton, half, ul, ll, ft, target, Vector3(0, 0, 1), 0.5f);
        CHECK((PoseIK::JointPosition(half, ft) - (ankle0 + (target - ankle0) * 0.5f)).Length() < 1e-3f);
      }
      // mistura andar + correr com os passos juntos; tocar uma vez
      CHECK(a.Play("Walk", 0.0f, PlayMode::Loop)); a.SetBlend("Run", 0.5f);
      CHECK(a.GetBlendName() == "Run" && std::fabs(a.GetBlendWeight() - 0.5f) < 1e-6f);
      a.Update(0.415f);                                                           // ciclo de 0.83 s: metade
      CHECK(std::fabs(a.GetTime() - 0.5f) < 0.01f);
      a.Play("Jump", 0.0f, PlayMode::Once); CHECK(a.GetBlendName().empty());
      a.Update(0.3f); CHECK(!a.IsFinished()); a.Update(0.5f); CHECK(a.IsFinished());
      a.loop = true; CHECK(!a.Play("Nada"));

      struct OneModel : AssetProvider { Model* m; Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string& p) override { return p == "Assets/Models/aventureiro.glb" ? m : nullptr; } } one; one.m = &heroi;
      auto ankleY = [&](GameObject& o, HumanBone b) { const HumanoidMap& m = Locomotion::Bones(o); return o.GetWorldMatrix().TransformPoint(PoseIK::JointPosition(o.GetAnimator().GetModelMatrices(), m.Get(b))).y; };

      { // estados automaticos com um corpo Character (o modelo e filho da capsula)
        Scene s;
        GameObject& floor = s.CreateGameObject("Chao"); floor.SetBoxCollider({60, 0.5f, 60}, {0, -0.5f, 0});
        GameObject& p = s.CreateGameObject("Jogador"); p.SetCapsuleCollider(0.3f, 0.6f); p.SetBodyType(BodyType::Character); p.GetTransform().SetPosition({0, 0.95f, 0});
        GameObject& modelo = s.CreateGameObject("Modelo"); modelo.SetParent(&p); modelo.GetTransform().SetPosition({0, -0.9f, 0});
        modelo.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        modelo.GetLocomotion().enabled = true;
        Vector3 want(0, 0, 0);
        p.SetUpdateCallback([&](GameObject& self, float) { RigidBody& b = self.GetBody(); b.velocity.x = want.x; b.velocity.z = want.z; });
        Run(s, 0.6f);
        const LocomotionRuntime& mv = modelo.GetMovement();
        CHECK(Locomotion::FindMover(modelo) == &p && mv.state == MoveState::Idle && modelo.GetAnimator().GetCurrentName() == "Idle");
        CHECK(modelo.GetLocomotion().clips[1] == "Walk");                        // achou as animacoes sozinho
        want = Vector3(0, 0, 1.5f); Run(s, 1.0f);
        const float walkRate = modelo.GetAnimator().rate;
        std::cout << "42 andando: " << mv.speed << " m/s estado=" << MoveStateId(mv.state) << " ritmo=" << walkRate << "\n";
        CHECK(mv.state == MoveState::Walk && modelo.GetAnimator().GetCurrentName() == "Walk" && std::fabs(walkRate - 1.0f) < 0.15f && modelo.GetAnimator().GetBlendWeight() < 0.05f);
        want = Vector3(0, 0, 3.0f); Run(s, 1.0f);
        const float mid = modelo.GetAnimator().GetBlendWeight();
        CHECK(mid > 0.38f && mid < 0.62f && modelo.GetAnimator().GetBlendName() == "Run");   // meio a meio
        want = Vector3(0, 0, 4.5f); Run(s, 1.0f);
        CHECK(mv.state == MoveState::Run && modelo.GetAnimator().GetBlendWeight() > 0.95f && std::fabs(modelo.GetAnimator().rate - 1.0f) < 0.15f);
        // parado, pula: pulando -> caindo -> aterrissando -> parado
        want = Vector3(0, 0, 0); Run(s, 1.0f);
        CHECK(mv.state == MoveState::Idle);
        std::vector<MoveState> seen{ mv.state };
        p.GetBody().velocity.y = 6.5f;
        for (int i = 0; i < 180; ++i) { s.Update(1 / 60.0f); if (seen.empty() || seen.back() != mv.state) seen.push_back(mv.state); }
        std::string sequence; for (MoveState st : seen) sequence += std::string(MoveStateId(st)) + " ";
        std::cout << "42 pulo: " << sequence << "\n";
        CHECK(seen.size() >= 5 && seen[0] == MoveState::Idle && seen[1] == MoveState::Jump && seen[2] == MoveState::Fall && seen[3] == MoveState::Land && seen.back() == MoveState::Idle);
        // caiu de um lugar alto sem pular: caindo direto
        p.GetTransform().SetPosition({0, 6, 0}); p.GetBody().velocity = Vector3(0, 0, 0); Run(s, 0.4f);
        CHECK(mv.state == MoveState::Fall && modelo.GetAnimator().GetCurrentName() == "Fall");
        Run(s, 2.0f); CHECK(mv.state == MoveState::Idle);
      }

      { // pes no chao: um pe no degrau; depois um pe fora da beirada (o quadril desce)
        Scene s;
        GameObject& floor = s.CreateGameObject("Chao"); floor.SetBoxCollider({20, 0.5f, 20}, {0, -0.5f, 0});
        GameObject& degrau = s.CreateGameObject("Degrau"); degrau.SetBoxCollider({0.5f, 0.125f, 1}); degrau.GetTransform().SetPosition({0.55f, 0.125f, 0});   // x de 0.05 a 1.05
        GameObject& modelo = s.CreateGameObject("Modelo");
        modelo.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        modelo.GetLocomotion().enabled = true;
        modelo.GetLocomotion().feetIK = false; Run(s, 0.5f);
        const float semL = ankleY(modelo, HumanBone::FootL), semR = ankleY(modelo, HumanBone::FootR);
        modelo.GetLocomotion().feetIK = true; Run(s, 1.0f);
        const float comL = ankleY(modelo, HumanBone::FootL), comR = ankleY(modelo, HumanBone::FootR);
        std::cout << "42 pes: sem IK " << semL << "/" << semR << ", com IK no degrau de 25 cm " << comL << "/" << comR << "\n";
        CHECK(std::fabs(comL - (semL + 0.25f)) < 0.02f && std::fabs(comR - semR) < 0.02f && modelo.GetMovement().state == MoveState::Idle);
        // em cima do degrau com o pe direito para fora: desce 25 cm
        modelo.GetTransform().SetPosition({0.0f, 0.25f, 0}); Run(s, 1.0f);
        const float hipsY = modelo.GetWorldMatrix().TransformPoint(PoseIK::JointPosition(modelo.GetAnimator().GetModelMatrices(), Locomotion::Bones(modelo).Get(HumanBone::Hips))).y;
        const float foraR = ankleY(modelo, HumanBone::FootR), dentroL = ankleY(modelo, HumanBone::FootL);
        std::cout << "42 beirada: quadril y=" << hipsY << " pe de fora " << foraR << " pe de dentro " << dentroL << "\n";
        CHECK(std::fabs(foraR - semR) < 0.02f && std::fabs(dentroL - (semL + 0.25f)) < 0.02f && hipsY < 0.25f + 0.95f - 0.2f);
        // desligado: volta a pose da animacao
        modelo.GetLocomotion().feetIK = false; Run(s, 1.0f);
        CHECK(std::fabs(ankleY(modelo, HumanBone::FootR) - (semR + 0.25f)) < 0.02f);
      }

      { // olhar: alvo ao lado, alvo alem do limite (para no limite) e alvo atras (desiste)
        Scene s;
        GameObject& modelo = s.CreateGameObject("Modelo"); modelo.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        GameObject& alvo = s.CreateGameObject("Alvo"); alvo.GetTransform().SetPosition({2, 1.7f, 2});
        modelo.GetLocomotion().lookAt = true; modelo.GetLocomotion().lookTarget = "Alvo";
        const HumanoidMap& m = Locomotion::Bones(modelo);
        const Vector3 local = PoseIK::RestLocalDirection(set.skeleton, m.Get(HumanBone::Head), Vector3(0, 0, 1));
        auto headAngle = [&](const Vector3& point) {
          const auto& model = modelo.GetAnimator().GetModelMatrices();
          const Vector3 head = PoseIK::JointPosition(model, m.Get(HumanBone::Head));
          return Rotation::Angle(PoseIK::CurrentDirection(model, m.Get(HumanBone::Head), local), point - head) * 57.2958f; };
        Run(s, 1.5f);
        const float a1 = headAngle(alvo.GetTransform().position);
        alvo.GetTransform().SetPosition({3, 1.6f, 0.53f}); Run(s, 1.5f);             // ~80 graus: limite de 70
        const float a2 = headAngle(Vector3(0, 1.6f, 1));
        alvo.GetTransform().SetPosition({0, 1.7f, -3}); Run(s, 1.5f);
        const float a3 = headAngle(Vector3(0, 1.6f, 1));
        std::cout << "42 olhar: erro " << a1 << " graus; alem do limite vira " << a2 << " graus; atras " << a3 << " graus (peso " << modelo.GetMovement().lookWeight << ")\n";
        CHECK(a1 < 3.0f && std::fabs(a2 - 70.0f) < 4.0f && a3 < 8.0f && modelo.GetMovement().lookWeight < 0.01f);
      }

      { // Lua: estado, olhar, alvo da mao, animacao por cima, erros
        Scene s;
        GameObject& floor = s.CreateGameObject("Chao"); floor.SetBoxCollider({20, 0.5f, 20}, {0, -0.5f, 0});
        GameObject& modelo = s.CreateGameObject("Modelo"); modelo.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        modelo.GetLocomotion().enabled = true;
        GameObject& alavanca = s.CreateGameObject("Alavanca"); alavanca.GetTransform().SetPosition({-0.35f, 1.15f, 0.35f});
        Input input; ScriptServices sv; sv.input = &input; int errors = 0;
        sv.onError = [&](const std::string& msg) { ++errors; std::cout << "    erro: " << msg << "\n"; };
        ScriptSystem scripts; CHECK(scripts.Initialize(s, sv));
        auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); s.Update(1.0f / 60.0f); } };
        auto lua = [&](const std::string& code) { std::string err; const bool ok = scripts.RunString(code, "teste", err); if (!ok) std::cout << "    " << err << "\n"; return ok; };
        scripts.ResetGameData(); scripts.Start(); step(10);
        CHECK(lua("m = Scene.Find('Modelo') assert(m.autoAnimate and m.movementState == 'parado' and m.feetIK)"));
        CHECK(lua("m:SetIKTarget('maoDireita', Scene.Find('Alavanca'))"));
        step(40);
        const HumanoidMap& mp = Locomotion::Bones(modelo);
        const Vector3 hand = PoseIK::JointPosition(modelo.GetAnimator().GetModelMatrices(), mp.Get(HumanBone::HandR));
        std::cout << "42 mao na alavanca: " << (hand - alavanca.GetTransform().position).Length() * 100 << " cm\n";
        CHECK((hand - alavanca.GetTransform().position).Length() < 0.02f);
        CHECK(lua("m:ClearIKTarget('maoDireita') m:HeadLookAt(Vec3(2, 1.7, 2)) m:PlayAnimationOnce('Land')"));
        step(3);
        CHECK(modelo.GetMovement().suspended && modelo.GetAnimator().GetCurrentName() == "Land");
        step(40);
        CHECK(!modelo.GetMovement().suspended && modelo.GetAnimator().GetCurrentName() == "Idle" && modelo.GetMovement().lookWeight > 0.9f);
        CHECK(lua("m:PlayAnimation('Fall') assert(m.animation == 'Fall')")); step(30);
        CHECK(modelo.GetAnimator().GetCurrentName() == "Fall");                  // por cima ate StopAnimation
        CHECK(lua("m:StopAnimation() m:StopHeadLook()")); step(30);
        CHECK(modelo.GetAnimator().GetCurrentName() == "Idle" && modelo.GetMovement().lookWeight < 0.1f);
        CHECK(!lua("m:SetIKTarget('rabo', Vec3(0, 0, 0))") && !lua("m:HeadLookAt('NaoExiste')"));
        CHECK(lua("m.autoAnimate = false assert(m.movementState == '')"));
        CHECK(errors == 0);
      }


      { // Smart Setup com esqueleto humano liga o Movimento; o Controle de Personagem deixa ele animar
        Scene sc;
        GameObject& chao = sc.CreateGameObject("Chao"); chao.GetTransform().position = Vector3(0, -0.5f, 0); chao.SetBoxCollider(Vector3(30, 0.5f, 30));
        GameObject& root = sc.CreateGameObject("aventureiro"); root.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        for (size_t i = 0; i < heroi.parts.size(); ++i) { GameObject& part = sc.CreateGameObject(heroi.parts[i].name.c_str()); part.SetMesh(heroi.parts[i].mesh, MeshSource::FromModel("Assets/Models/aventureiro.glb", heroi.parts[i].name, static_cast<int>(i))); part.SetParent(&root); }
        using namespace VertexEditor;
        const SmartAnalysis an = AnalyzeObject(sc, root);
        std::vector<std::string> notes;
        PlayableOptions po = DefaultPlayableOptions(an); po.addCamera = false; po.canAttack = false;
        GameObject* jog = ApplyPlayableCharacter(sc, root, an, po, &notes);
        bool noted = false; for (const std::string& n : notes) if (n.find("Movimento") != std::string::npos) noted = true;
        CHECK(jog && noted && root.GetLocomotion().enabled && root.GetLocomotion().clips[1] == "Walk" && root.GetLocomotion().clips[3] == "Jump" && root.GetLocomotion().clips[5] == "Land");
        Input input; ScriptServices sv; sv.input = &input; int errs = 0;
        sv.onError = [&](const std::string& m) { ++errs; std::cout << "    erro: " << m << "\n"; };
        ScriptSystem scripts; CHECK(scripts.Initialize(sc, sv));
        auto key = [&input](SDL_Scancode code, bool down) { SDL_Event e{}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.scancode = code; e.key.down = down; input.ProcessEvent(e); };
        auto step = [&](int n) { for (int i = 0; i < n; ++i) { scripts.Update(1.0f / 60.0f); sc.Update(1.0f / 60.0f); input.BeginFrame(); } };
        scripts.ResetGameData(); scripts.Start(); step(30);
        CHECK(root.GetMovement().state == MoveState::Idle && root.GetAnimator().GetCurrentName() == "Idle");
        key(SDL_SCANCODE_W, true); step(60);
        const MoveState andando = root.GetMovement().state;
        std::cout << "42 Smart Setup + W: " << MoveStateId(andando) << " a " << root.GetMovement().speed << " m/s, animacao " << root.GetAnimator().GetCurrentName() << "+" << root.GetAnimator().GetBlendName() << "\n";
        CHECK((andando == MoveState::Walk || andando == MoveState::Run) && root.GetAnimator().GetCurrentName() == "Walk" && !root.GetMovement().suspended);
        key(SDL_SCANCODE_W, false); key(SDL_SCANCODE_SPACE, true); step(2); key(SDL_SCANCODE_SPACE, false);
        bool pulou = false; for (int i = 0; i < 40; ++i) { step(1); if (root.GetMovement().state == MoveState::Jump) pulou = true; }
        step(120);
        CHECK(pulou && root.GetMovement().state == MoveState::Idle && errs == 0);
      }
      { // arquivo: ida e volta
        Scene s; GameObject& o = s.CreateGameObject("Heroi"); o.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        LocomotionSettings& ls = o.GetLocomotion();
        ls.enabled = true; ls.AutoClips(set); ls.clips[5] = ""; ls.walkSpeed = 2.0f; ls.runSpeed = 6.0f; ls.matchSpeed = false;
        ls.feetIK = false; ls.maxStep = 0.3f; ls.alignFeet = false; ls.lookAt = true; ls.lookTarget = "Jogador"; ls.lookAngle = 50.0f;
        const std::string text = SceneSerializer::SaveSceneToString(s);
        Scene t; CHECK(SceneSerializer::LoadSceneFromString(t, text, one, "movimento"));
        const GameObject* r = t.FindGameObject("Heroi");
        CHECK(r && r->GetLocomotion().enabled && r->GetLocomotion().clips[1] == "Walk" && r->GetLocomotion().clips[5].empty() && r->GetLocomotion().walkSpeed == 2.0f &&
              r->GetLocomotion().runSpeed == 6.0f && !r->GetLocomotion().matchSpeed && !r->GetLocomotion().feetIK && std::fabs(r->GetLocomotion().maxStep - 0.3f) < 1e-5f &&
              !r->GetLocomotion().alignFeet && r->GetLocomotion().lookAt && r->GetLocomotion().lookTarget == "Jogador" && r->GetLocomotion().lookAngle == 50.0f);
        CHECK(SceneSerializer::SaveSceneToString(t) == text);
        Scene plain; GameObject& b = plain.CreateGameObject("Sem"); b.SetAnimator(heroi.animation, "Assets/Models/aventureiro.glb");
        CHECK(SceneSerializer::SaveSceneToString(plain).find("movement") == std::string::npos);   // sem Movimento nao escreve nada
      }
    }
    std::cout << "42 movimento (ossos, IK, mistura, estados, pes no degrau, olhar, Lua, arquivo) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 43. RHI: o renderizador fala com a placa por uma camada so (OpenGL 3.3 e OpenGL ES 3.0, o do celular)
    const int before = fails;
    namespace R = ::Vertex::RHI;
    for (R::Backend backend : { R::Backend::OpenGL, R::Backend::OpenGLES }) {
      CHECK(!R::IsReady());
      { Texture semPlaca; CHECK(!semPlaca.CreateSolidColor(255, 0, 0)); }                 // sem dispositivo: falha sem travar
      SDL_Window* window = nullptr;
      if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        const SDL_WindowFlags flags = static_cast<SDL_WindowFlags>(R::PrepareWindow(backend)) | SDL_WINDOW_HIDDEN;
        window = SDL_CreateWindow("rhi", 64, 64, flags);
      }
      if (!window || !R::CreateDevice(backend, window)) {
        std::cout << "43 RHI: sem tela/" << R::BackendName(backend) << " aqui (" << SDL_GetError() << "), pulado\n";
      } else {
        R::Device& gpu = R::Get();
        CHECK(R::IsReady() && gpu.GetBackend() == backend && std::string(R::BackendName(R::Backend::Vulkan)) == "Vulkan");
        CHECK(!gpu.GetInfo().version.empty() && !gpu.GetInfo().device.empty() && gpu.GetInfo().maxTextureUnits >= 16 && gpu.GetInfo().maxTextureSize >= 1024);
        std::cout << "43 RHI: " << R::BackendName(gpu.GetBackend()) << " em " << gpu.GetInfo().device << "\n";
        auto pixel = [&](R::FramebufferHandle fb, int x, int y) { unsigned char p[4] = {}; gpu.ReadPixels(fb, 0, x, y, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, p, 1);
                                                                   return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; };
        // textura com pixels, presa num framebuffer e lida de volta
        const unsigned char px[16] = { 255,0,0,255,  0,255,0,255,  0,0,255,255,  255,255,255,255 };
        R::TextureDesc d; d.width = 2; d.height = 2; d.data = px; d.rowAlignment = 1;
        R::TextureHandle tex = gpu.CreateTexture(d);
        R::FramebufferHandle fb = gpu.CreateFramebuffer();
        gpu.AttachColor(fb, 0, R::Attachment{ tex, {}, 0, -1 });
        CHECK(tex && fb && gpu.IsFramebufferComplete(fb));
        CHECK(pixel(fb, 0, 0) == (int)0xFF0000FF && pixel(fb, 1, 0) == (int)0x00FF00FF && pixel(fb, 0, 1) == (int)0x0000FFFF && pixel(fb, 1, 1) == (int)0xFFFFFFFF);
        // pedaco novo, limpar, copiar
        const unsigned char amarelo[4] = { 255, 255, 0, 255 };
        R::TextureUpdate up; up.x = 1; up.y = 1; up.width = 1; up.height = 1; up.data = amarelo; up.rowAlignment = 1;
        gpu.UpdateTexture(tex, up);
        CHECK(pixel(fb, 1, 1) == (int)0xFFFF00FF && pixel(fb, 0, 0) == (int)0xFF0000FF);
        R::TextureDesc d2; d2.width = 2; d2.height = 2;
        R::TextureHandle tex2 = gpu.CreateTexture(d2);
        R::FramebufferHandle fb2 = gpu.CreateFramebuffer();
        gpu.AttachColor(fb2, 0, R::Attachment{ tex2, {}, 0, -1 });
        gpu.Blit(fb, fb2, 0, 0, 2, 2, 0, 0, 2, 2, R::BlitMask::Color, R::Filter::Nearest);
        CHECK(pixel(fb2, 1, 1) == (int)0xFFFF00FF && pixel(fb2, 1, 0) == (int)0x00FF00FF);
        gpu.BindFramebuffer(fb2); gpu.SetViewport(0, 0, 2, 2);
        gpu.Clear(R::ClearColor, 0.0f, 0.0f, 1.0f, 1.0f);
        CHECK(pixel(fb2, 0, 0) == (int)0x0000FFFF);
        // guardar e voltar o destino; area de desenho
        const R::FramebufferBinding saved = gpu.SaveFramebufferBinding();
        gpu.BindFramebuffer(fb); CHECK(gpu.GetBoundFramebuffer() == fb);
        gpu.RestoreFramebufferBinding(saved); CHECK(gpu.GetBoundFramebuffer() == fb2);
        int vp[4]; gpu.GetViewport(vp); CHECK(vp[2] == 2 && vp[3] == 2);
        // face de cubo e camada de pilha como destino
        R::TextureDesc dc; dc.type = R::TextureType::Cube; dc.width = dc.height = 4;
        R::TextureHandle cube = gpu.CreateTexture(dc);
        R::TextureDesc da; da.type = R::TextureType::Texture2DArray; da.width = da.height = 4; da.layers = 3;
        R::TextureHandle array = gpu.CreateTexture(da);
        CHECK(gpu.GetTextureType(cube) == R::TextureType::Cube && gpu.GetTextureType(array) == R::TextureType::Texture2DArray);
        R::FramebufferHandle fb3 = gpu.CreateFramebuffer();
        gpu.AttachColor(fb3, 0, R::Attachment{ cube, {}, 0, 3 });
        gpu.BindFramebuffer(fb3); gpu.SetViewport(0, 0, 4, 4); gpu.Clear(R::ClearColor, 1, 0, 1, 1);
        const bool cubeOk = gpu.IsFramebufferComplete(fb3) && pixel(fb3, 2, 2) == (int)0xFF00FFFF;
        gpu.AttachColor(fb3, 0, R::Attachment{ array, {}, 0, 2 });
        gpu.Clear(R::ClearColor, 0, 1, 1, 1);
        CHECK(cubeOk && gpu.IsFramebufferComplete(fb3) && pixel(fb3, 1, 1) == (int)0x00FFFFFF);
        // desenhar: programa + uniform + triangulo da tela toda, depois mistura somando
        const char* vs = "#version 330 core\nvoid main(){ vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
        const char* fs = "#version 330 core\nuniform vec4 uCor; out vec4 o; void main(){ o = uCor; }\n";
        std::string log;
        R::ProgramHandle prog = gpu.CreateProgram(vs, fs, "teste", log);
        CHECK(prog && log.empty());
        R::VertexInputHandle empty = gpu.CreateVertexInput(R::VertexInputDesc{});
        gpu.BindFramebuffer(fb2); gpu.SetViewport(0, 0, 2, 2);
        gpu.SetDepthTest(false); gpu.SetCullMode(R::CullMode::None); gpu.SetBlend(R::BlendState::Off());
        gpu.UseProgram(prog); gpu.SetUniformVec4(gpu.GetUniformLocation(prog, "uCor"), 0.0f, 1.0f, 0.0f, 1.0f);
        gpu.BindVertexInput(empty); gpu.Draw(R::Primitive::Triangles, 0, 3);
        CHECK(pixel(fb2, 1, 1) == (int)0x00FF00FF);
        gpu.Clear(R::ClearColor, 0.25f, 0.25f, 0.25f, 1.0f);
        gpu.SetBlend(R::BlendState::Additive());
        gpu.SetUniformVec4(gpu.GetUniformLocation(prog, "uCor"), 0.25f, 0.25f, 0.25f, 0.0f);
        gpu.Draw(R::Primitive::Triangles, 0, 3);
        unsigned char mix[4] = {}; gpu.ReadPixels(fb2, 0, 0, 0, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, mix, 1);
        CHECK(mix[0] >= 126 && mix[0] <= 129);                                             // 0.25 + 0.25
        gpu.SetBlend(R::BlendState::Off());
        // vertices + indices + instancias: dois quadrados, um por instancia (deslocamento pelo buffer de instancias)
        const char* vsi = "#version 330 core\nlayout(location=0) in vec2 aPos; layout(location=6) in vec2 aDesloca; void main(){ gl_Position = vec4(aPos + aDesloca, 0.0, 1.0); }\n";
        R::ProgramHandle progi = gpu.CreateProgram(vsi, fs, "instancias", log);
        const float quad[8] = { -1,-1,  0,-1,  0,1,  -1,1 };
        const unsigned int idx[6] = { 0,1,2, 0,2,3 };
        const float desloca[4] = { 0,0,  1,0 };
        R::BufferHandle vb = gpu.CreateBuffer(R::BufferType::Vertex, sizeof(quad), quad, R::BufferUsage::Static);
        R::BufferHandle ib = gpu.CreateBuffer(R::BufferType::Index, sizeof(idx), idx, R::BufferUsage::Static);
        R::BufferHandle inst = gpu.CreateBuffer(R::BufferType::Vertex, sizeof(desloca), desloca, R::BufferUsage::Dynamic);
        const R::VertexAttribute pos{ 0, 2, R::AttributeType::Float, false, 8, 0 };
        R::VertexInputDesc in; in.vertexBuffer = vb; in.indexBuffer = ib; in.attributes = &pos; in.attributeCount = 1;
        R::VertexInputHandle mesh = gpu.CreateVertexInput(in);
        R::VertexAttribute col{ 6, 2, R::AttributeType::Float, false, 8, 0 }; col.perInstance = true;
        gpu.Clear(R::ClearColor, 0, 0, 0, 1);
        gpu.UseProgram(progi); gpu.SetUniformVec4(gpu.GetUniformLocation(progi, "uCor"), 1.0f, 0.0f, 0.0f, 1.0f);
        gpu.SetInstanceAttributes(mesh, inst, &col, 1, 0);
        gpu.DrawIndexedInstanced(R::Primitive::Triangles, 6, R::IndexType::UInt32, 1);           // so a 1a instancia: metade esquerda
        CHECK(prog && progi && mesh && pixel(fb2, 0, 0) == (int)0xFF0000FF && pixel(fb2, 1, 0) == (int)0x000000FF);
        gpu.DrawIndexedInstanced(R::Primitive::Triangles, 6, R::IndexType::UInt32, 2);           // as duas: tudo vermelho
        CHECK(pixel(fb2, 1, 0) == (int)0xFF0000FF);
        gpu.Clear(R::ClearColor, 0, 0, 0, 1);
        gpu.SetInstanceAttributes(mesh, inst, &col, 1, 8);                                      // comecando na 2a: so a direita
        gpu.DrawIndexedInstanced(R::Primitive::Triangles, 6, R::IndexType::UInt32, 1);
        CHECK(pixel(fb2, 0, 0) == (int)0x000000FF && pixel(fb2, 1, 0) == (int)0xFF0000FF);
        gpu.BindVertexInput({});
        // shader com erro: devolve 0 e o motivo
        R::ProgramHandle bad = gpu.CreateProgram(vs, "#version 330 core\nvoid main(){ isso nao compila }\n", "quebrado", log);
        CHECK(!bad && log.find("fragment") != std::string::npos && log.find("quebrado") != std::string::npos);
        // classes da engine por cima da RHI
        Texture t; CHECK(t.CreateSolidColor(10, 20, 30) && t.GetHandle() && t.GetID() == gpu.NativeTexture(t.GetHandle()));
        ::Vertex::RenderTarget rt; CHECK(rt.Resize(8, 8) && rt.GetFramebuffer() && rt.GetColorHandle());
        Shader sh; CHECK(sh.LoadFromSource(vs, fs) && sh.GetHandle());
        unsigned int glErr = 0; for (unsigned int e = gpu.PopError(); e != 0 && glErr < 16; e = gpu.PopError()) ++glErr;
        CHECK(glErr == 0);
        // tudo liberado: os handles voltam a 0
        t.Destroy(); rt.Destroy(); sh.Destroy();
        for (R::TextureHandle* h : { &tex, &tex2, &cube, &array }) gpu.DestroyTexture(*h);
        for (R::FramebufferHandle* h : { &fb, &fb2, &fb3 }) gpu.DestroyFramebuffer(*h);
        for (R::BufferHandle* h : { &vb, &ib, &inst }) gpu.DestroyBuffer(*h);
        gpu.DestroyVertexInput(mesh); gpu.DestroyVertexInput(empty); gpu.DestroyProgram(prog); gpu.DestroyProgram(progi);
        CHECK(!tex && !fb && !vb && !mesh && !prog && gpu.PopError() == 0);
        R::DestroyDevice();
        CHECK(!R::IsReady());
      }
      if (window) SDL_DestroyWindow(window);
    }
    std::cout << "43 RHI no OpenGL e no OpenGL ES (texturas, framebuffers, cubo, pilha, copia, programas, mistura, instancias, erros) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 44. Vulkan, etapa 1: shaders em SPIR-V com reflexao, e instancia/placa/device/memoria pelo volk + VMA
    const int before = fails;
#ifdef VERTEX_VULKAN
    namespace R = ::Vertex::RHI;
    // ---- leitor da reflexao (texto do glslang -q) ----
    {
      const char* texto =
        "/x/a.vert\n/x/a.frag\nUniform reflection:\n"
        "uMask: offset -1, type 8b5e, size 1, index -1, binding 0, stages 16\n"
        "uRadius: offset 8, type 1404, size 1, index 0, binding -1, stages 16\n"
        "uLuz: offset 16, type 8b51, size 4, index 0, binding -1, stages 16, arrayStride 16, topLevelArrayStride 16\n\n"
        "Uniform block reflection:\n"
        "gl_DefaultUniformBlock: offset -1, type ffffffff, size 76, index 0, binding 1, stages 16, numMembers 2\n\n"
        "Pipeline input reflection:\ngl_VertexIndex: offset 0, type 1404, size 1, index 0, binding -1, stages 1\n";
      R::ShaderReflection r; std::string err;
      CHECK(r.Parse(texto, err) && r.blockBinding == 1 && r.blockSize == 76 && r.uniforms.size() == 2 && r.samplers.size() == 1);
      int off = -1;
      CHECK(r.FindUniform("uRadius", &off) && off == 8 && r.FindUniform("uLuz[2]", &off) && off == 48 && !r.FindUniform("uLuz[4]") && !r.FindUniform("uNada"));
      CHECK(r.FindSampler("uMask") && r.FindSampler("uMask")->binding == 0 && R::IsSamplerType(r.FindSampler("uMask")->type));
      R::ShaderReflection ruim;
      CHECK(!ruim.Parse("isso nao e reflexao", err) && !err.empty());
      CHECK(!ruim.Parse(std::string(texto).replace(std::string(texto).find("size 76"), 7, "size 20"), err) && err.find("uLuz") != std::string::npos);   // passa do bloco
    }
    // ---- todos os programas da engine foram para SPIR-V no build ----
    {
      const char* programas[] = { "basic", "shadow", "sky", "post", "fxaa", "bloom_down", "bloom_up", "ssao", "particle", "impostor_capture", "debug", "line", "outline", "ui" };
      int ok = 0; size_t uniforms = 0, texturas = 0;
      for (const char* nome : programas) {
        const std::string dir = std::string("Shaders/spirv/") + nome + "/";
        bool spirv = true;
        for (const char* st : { "vert.spv", "frag.spv" }) {
          std::ifstream f(dir + st, std::ios::binary); std::uint32_t magic = 0;
          f.read(reinterpret_cast<char*>(&magic), 4);
          spirv = spirv && f && magic == 0x07230203u;                                     // numero magico do SPIR-V
        }
        R::ShaderReflection r; std::string err;
        const bool lido = r.LoadFile(dir + "reflection.txt", err);
        if (!lido) std::cout << "    " << nome << ": " << err << "\n";
        if (spirv && lido) { ++ok; uniforms += r.uniforms.size(); texturas += r.samplers.size(); }
      }
      R::ShaderReflection basic, outline; std::string err;
      CHECK(basic.LoadFile("Shaders/spirv/basic/reflection.txt", err) && outline.LoadFile("Shaders/spirv/outline/reflection.txt", err));
      const R::ShaderReflection::Uniform* bones = basic.FindUniform("uBones");
      int sh2 = -1; const R::ShaderReflection::Uniform* sh = basic.FindUniform("uSH[2]", &sh2);
      std::cout << "44 SPIR-V: " << ok << " de 14 programas, " << uniforms << " uniforms e " << texturas << " texturas na reflexao; bloco do basic = " << basic.blockSize << " bytes\n";
      CHECK(ok == 14 && bones && bones->count == 100 && bones->arrayStride == 64 && bones->type == (unsigned)R::ShaderDataType::Mat4);
      CHECK(sh && sh2 == sh->offset + 32 && basic.FindSampler("uShadowMap") && basic.FindSampler("uSkyTexture") && basic.blockStages == 17);
      CHECK(outline.blockSize == 28 && outline.FindUniform("uColor", &sh2) && sh2 == 16 && outline.FindSampler("uMask"));
      CHECK(basic.blockBinding == 0 && outline.blockBinding == 0 && outline.FindSampler("uMask")->binding == 1);   // bloco no 0, texturas do 1 em diante
    }
    // ---- Vulkan de verdade ----
    namespace VK = ::Vertex::RHI::Vulkan;
    CHECK(SDL_InitSubSystem(SDL_INIT_VIDEO));
    {
      // Maquina sem Vulkan (driver apontando para nada): falha limpa, com o motivo.
      const char* icdAntes = SDL_getenv("VK_ICD_FILENAMES");
      const std::string guardado = icdAntes ? icdAntes : "";
      SDL_setenv_unsafe("VK_ICD_FILENAMES", "/nao/existe/icd.json", 1);
      VK::ContextInfo semInfo; std::string semErro;
      const bool semVulkan = !VK::Probe(VK::ContextOptions{}, semInfo, semErro);
      std::cout << "44 sem driver Vulkan: " << semErro << "\n";
      CHECK(semVulkan && !semErro.empty());
      if (icdAntes) SDL_setenv_unsafe("VK_ICD_FILENAMES", guardado.c_str(), 1); else SDL_unsetenv_unsafe("VK_ICD_FILENAMES");
    }
    VK::ContextInfo info; std::string erro;
    if (!VK::Probe(VK::ContextOptions{}, info, erro)) {
      std::cout << "44 Vulkan: nao disponivel aqui (" << erro << "), resto pulado\n";
    } else {
      std::cout << "44 Vulkan: " << info.deviceName << " (" << info.deviceType << ", Vulkan " << VK::VersionText(info.apiVersion) << ", carregador " << VK::VersionText(info.loaderVersion) << ")\n";
      CHECK(info.apiVersion >= VK_API_VERSION_1_3 && !info.deviceName.empty() && !info.devices.empty() && !info.canPresent);
      // com janela: superficie + fila que apresenta; memoria pelo VMA
      SDL_Window* janela = SDL_CreateWindow("vk", 64, 64, static_cast<SDL_WindowFlags>(R::PrepareWindow(R::Backend::Vulkan)) | SDL_WINDOW_HIDDEN);
      CHECK(janela != nullptr);
      VK::VulkanContext ctx; VK::ContextOptions op; op.window = janela;
      const bool criou = janela && ctx.Create(op, erro);
      if (!criou) std::cout << "    " << erro << "\n";
      CHECK(criou && ctx.IsReady() && ctx.GetInfo().canPresent && ctx.GetSurface() != VK_NULL_HANDLE && ctx.GetQueue() != VK_NULL_HANDLE && ctx.GetAllocator());
      if (criou) {
        VkBufferCreateInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; bi.size = 65536; bi.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        VmaAllocationCreateInfo ai{}; ai.usage = VMA_MEMORY_USAGE_AUTO; ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VkBuffer buf = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VmaAllocationInfo mapped{};
        const VkResult r = vmaCreateBuffer(ctx.GetAllocator(), &bi, &ai, &buf, &alloc, &mapped);
        CHECK(r == VK_SUCCESS && buf != VK_NULL_HANDLE && mapped.pMappedData != nullptr);
        if (r == VK_SUCCESS) {
          std::memset(mapped.pMappedData, 0x5A, 65536);
          CHECK(static_cast<unsigned char*>(mapped.pMappedData)[65535] == 0x5A);
          vmaDestroyBuffer(ctx.GetAllocator(), buf, alloc);
        }
        CHECK(ctx.GetValidationMessages() == 0);
      }
      ctx.Destroy();
      CHECK(!ctx.IsReady());
      if (janela) SDL_DestroyWindow(janela);
    }
    std::cout << "44 Vulkan etapa 1 (SPIR-V de 14 programas, reflexao, sem driver, instancia, placa, janela, memoria) " << (fails == before ? "ok" : "COM FALHA") << "\n";
#else
    std::cout << "44 Vulkan: compilado sem VERTEX_VULKAN, pulado\n";
#endif
  }
  { // 45. Vulkan, etapa 2: a mesma cena desenhada pelo OpenGL e pelo Vulkan, comparada pixel a pixel
    const int before = fails;
#ifdef VERTEX_VULKAN
    namespace R = ::Vertex::RHI;
    namespace VK = ::Vertex::RHI::Vulkan;
    struct Cena {
      std::vector<unsigned char> imagem, tela;                                              // RGBA, linha 0 = baixo
      int telaW = 0, telaH = 0, programas = 0, pipelines = 0, quadros = 0, validacao = -1;
      float profundidade = -1.0f, fundo = -1.0f;
      int srgb[3] = { -1, -1, -1 };                                                         // mipmap 2D, mipmap pilha, copia
      unsigned int erros = 0;
      std::string erro, semSpirv;
    };
    const int W = 160, H = 120;
    auto desenhar = [&](R::Backend backend, Cena& out) -> bool {
      SDL_Window* janela = SDL_CreateWindow("cena", 200, 150, static_cast<SDL_WindowFlags>(R::PrepareWindow(backend)) | SDL_WINDOW_HIDDEN);
      if (!janela || !R::CreateDevice(backend, janela)) { out.erro = janela ? R::GetLastError() : SDL_GetError(); if (janela) SDL_DestroyWindow(janela); return false; }
      R::Device& gpu = R::Get();
      // alvo: cor RGBA8 + profundidade (texturas, como o renderizador usa)
      R::TextureDesc cd; cd.width = W; cd.height = H;
      R::TextureHandle cor = gpu.CreateTexture(cd);
      R::TextureDesc dd; dd.format = R::Format::Depth24; dd.width = W; dd.height = H;
      R::TextureHandle prof = gpu.CreateTexture(dd);
      R::FramebufferHandle fb = gpu.CreateFramebuffer();
      gpu.AttachColor(fb, 0, R::Attachment{ cor, {}, 0, -1 });
      gpu.AttachDepth(fb, R::Attachment{ prof, {}, 0, -1 }, false);
      Shader debug, linha, ui;
      out.programas = debug.LoadFromFiles("Shaders/debug.vert", "Shaders/debug.frag") + linha.LoadFromFiles("Shaders/line.vert", "Shaders/line.frag") +
                      ui.LoadFromFiles("Shaders/ui.vert", "Shaders/ui.frag");
      std::string log;
      R::ProgramHandle soGL = gpu.CreateProgram("#version 330 core\nvoid main(){}\n", "#version 330 core\nvoid main(){}\n", "soGL", log);   // sem SPIR-V no Vulkan
      if (soGL) gpu.DestroyProgram(soGL); else out.semSpirv = log;
      // cubo com uma cor por face (24 vertices: posicao + cor), 36 indices
      std::vector<float> cubo; std::vector<unsigned int> idx;
      const float faces[6][4][3] = { { {1,-1,-1},{1,1,-1},{1,1,1},{1,-1,1} }, { {-1,-1,1},{-1,1,1},{-1,1,-1},{-1,-1,-1} }, { {-1,1,1},{1,1,1},{1,1,-1},{-1,1,-1} },
                                     { {-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1} }, { {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1} }, { {1,-1,-1},{-1,-1,-1},{-1,1,-1},{1,1,-1} } };
      const float cores[6][3] = { {0.9f,0.2f,0.2f}, {0.2f,0.8f,0.3f}, {0.3f,0.4f,0.95f}, {0.9f,0.85f,0.2f}, {0.85f,0.3f,0.85f}, {0.2f,0.85f,0.85f} };
      for (int f = 0; f < 6; ++f) {
        for (int v = 0; v < 4; ++v) { for (int k = 0; k < 3; ++k) cubo.push_back(faces[f][v][k]); for (int k = 0; k < 3; ++k) cubo.push_back(cores[f][k]); cubo.push_back(1.0f); }
        const unsigned int b = static_cast<unsigned int>(f * 4);
        for (unsigned int i : { b, b + 1, b + 2, b, b + 2, b + 3 }) idx.push_back(i);   // anti-horario visto de fora
      }
      R::BufferHandle vb = gpu.CreateBuffer(R::BufferType::Vertex, cubo.size() * 4, cubo.data(), R::BufferUsage::Static);
      R::BufferHandle ib = gpu.CreateBuffer(R::BufferType::Index, idx.size() * 4, idx.data(), R::BufferUsage::Static);
      const R::VertexAttribute atr[2] = { { 0, 3, R::AttributeType::Float, false, 28, 0 }, { 1, 4, R::AttributeType::Float, false, 28, 12 } };
      R::VertexInputDesc in; in.vertexBuffer = vb; in.indexBuffer = ib; in.attributes = atr; in.attributeCount = 2;
      R::VertexInputHandle malha = gpu.CreateVertexInput(in);
      // grade de linhas no chao (buffer dinamico)
      std::vector<float> grade;
      for (int i = -4; i <= 4; ++i) {
        const float t = i * 0.5f;
        const float pontos[4][3] = { { t, -1.2f, -2.0f }, { t, -1.2f, 2.0f }, { -2.0f, -1.2f, t }, { 2.0f, -1.2f, t } };
        for (const auto& p : pontos) grade.insert(grade.end(), { p[0], p[1], p[2], 1.0f, 1.0f, 1.0f, 0.6f });
      }
      R::BufferHandle gb = gpu.CreateBuffer(R::BufferType::Vertex, grade.size() * 4, nullptr, R::BufferUsage::Dynamic);
      gpu.UpdateBuffer(gb, 0, grade.size() * 4, grade.data());
      R::VertexInputDesc gin; gin.vertexBuffer = gb; gin.attributes = atr; gin.attributeCount = 2;
      R::VertexInputHandle linhas = gpu.CreateVertexInput(gin);
      // ---- cena 3D ----
      using ::Vertex::Matrix4; using ::Vertex::Vector3;
      const Matrix4 vp = Matrix4::Perspective(1.05f, float(W) / H, 0.1f, 50.0f) * Matrix4::LookAt(Vector3(2.6f, 2.0f, 4.0f), Vector3(0, -0.2f, 0), Vector3(0, 1, 0));
      gpu.BindFramebuffer(fb); gpu.SetViewport(0, 0, W, H);
      gpu.ResetState(); gpu.SetDepthWrite(true); gpu.SetBlend(R::BlendState::Off());
      gpu.Clear(R::ClearColor | R::ClearDepth, 0.10f, 0.12f, 0.18f, 1.0f);
      linha.Use(); linha.SetFloat("uFadeDistance", 0.0f);
      gpu.BindVertexInput(malha);
      linha.SetMatrix4("uViewProjection", vp * Matrix4::RotationY(0.5f));
      gpu.DrawIndexed(R::Primitive::Triangles, 36, R::IndexType::UInt32);
      debug.Use(); debug.SetVector3("uColor", Vector3(0.92f, 0.92f, 0.96f));                    // cubo claro que atravessa o 1o: profundidade
      debug.SetMatrix4("uMVP", vp * Matrix4::Translation(Vector3(0.9f, 0.5f, 0.7f)) * Matrix4::Scale(Vector3(0.6f, 0.6f, 0.6f)));
      gpu.DrawIndexed(R::Primitive::Triangles, 36, R::IndexType::UInt32);
      debug.SetVector3("uColor", Vector3(1.0f, 0.95f, 0.4f));
      debug.SetMatrix4("uMVP", vp * Matrix4::Translation(Vector3(-1.6f, -0.4f, 0.3f)) * Matrix4::Scale(Vector3(0.5f, 0.5f, 0.5f)));
      gpu.SetWireframe(true); gpu.DrawIndexed(R::Primitive::Triangles, 36, R::IndexType::UInt32); gpu.SetWireframe(false);   // arame
      linha.Use(); linha.SetMatrix4("uViewProjection", vp);
      gpu.SetBlend(R::BlendState::AlphaKeepDestination()); gpu.SetDepthWrite(false);
      gpu.BindVertexInput(linhas); gpu.Draw(R::Primitive::Lines, 0, static_cast<int>(grade.size() / 7));
      gpu.SetDepthWrite(true); gpu.SetBlend(R::BlendState::Off());
      // ---- desenho numa textura (RenderTarget: cor + profundidade com estencil) ----
      ::Vertex::RenderTarget rt; rt.Resize(64, 64);
      gpu.BindFramebuffer(rt.GetFramebuffer()); gpu.SetViewport(0, 0, 64, 64);
      gpu.Clear(R::ClearColor | R::ClearDepth, 0.95f, 0.55f, 0.15f, 1.0f);
      gpu.BindVertexInput(malha);
      linha.SetMatrix4("uViewProjection", Matrix4::Perspective(1.0f, 1.0f, 0.1f, 20.0f) * Matrix4::LookAt(Vector3(2.5f, 2.5f, 3.0f), Vector3(0, 0, 0), Vector3(0, 1, 0)));
      gpu.DrawIndexed(R::Primitive::Triangles, 36, R::IndexType::UInt32);
      // ---- interface 2D por cima (pixels, (0,0) em cima), com troca do buffer no meio ----
      unsigned char xadrez[16 * 16 * 4];
      for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
        unsigned char* p = xadrez + (y * 16 + x) * 4; const bool claro = ((x / 4) + (y / 4)) % 2 == 0;
        p[0] = claro ? 240 : 30; p[1] = claro ? 240 : 60; p[2] = claro ? 240 : 200; p[3] = (x < 8) ? 255 : 128;
      }
      Texture xad; xad.CreateFromPixels(16, 16, xadrez, true, true);   // sRGB + mipmaps
      R::BufferHandle qb = gpu.CreateBuffer(R::BufferType::Vertex, 6 * 8 * 4, nullptr, R::BufferUsage::Dynamic);
      const R::VertexAttribute qa[3] = { { 0, 2, R::AttributeType::Float, false, 32, 0 }, { 1, 2, R::AttributeType::Float, false, 32, 8 }, { 2, 4, R::AttributeType::Float, false, 32, 16 } };
      R::VertexInputDesc qin; qin.vertexBuffer = qb; qin.attributes = qa; qin.attributeCount = 3;
      R::VertexInputHandle quad = gpu.CreateVertexInput(qin);
      auto retangulo = [&](float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
        const float v[48] = { x0,y0,0,0,r,g,b,a,  x1,y0,1,0,r,g,b,a,  x1,y1,1,1,r,g,b,a,  x0,y0,0,0,r,g,b,a,  x1,y1,1,1,r,g,b,a,  x0,y1,0,1,r,g,b,a };
        gpu.UpdateBuffer(qb, 0, sizeof(v), v);
        gpu.Draw(R::Primitive::Triangles, 0, 6);
      };
      gpu.BindFramebuffer(fb); gpu.SetViewport(0, 0, W, H);
      gpu.SetDepthTest(false); gpu.SetCullMode(R::CullMode::None); gpu.SetBlend(R::BlendState::AlphaKeepDestination());
      ui.Use(); ui.SetVector2("uScreenSize", float(W), float(H)); ui.SetInt("uTexture", 2);
      gpu.BindVertexInput(quad);
      gpu.BindTexture(2, rt.GetColorHandle()); retangulo(6, 6, 54, 54, 1, 1, 1, 1);                // a textura desenhada acima
      gpu.BindTexture(2, xad.GetHandle()); retangulo(104, 70, 152, 112, 1, 0.9f, 0.8f, 1);         // xadrez com alfa
      retangulo(70, 8, 82, 20, 1, 1, 1, 1);                                                          // xadrez pequeno: le os mipmaps
      gpu.UnbindTexture(2); retangulo(64, 96, 96, 112, 0.3f, 1, 0.4f, 1);                            // sem textura: preto vezes a cor
      gpu.ResetState(); gpu.SetBlend(R::BlendState::Off());
      // ---- leitura: profundidade no centro do cubo e no fundo, e a imagem ----
      gpu.ReadPixels(fb, -1, 80, 66, 1, 1, R::PixelLayout::Depth, R::PixelType::Float, &out.profundidade, 4);
      gpu.ReadPixels(fb, -1, 2, H - 3, 1, 1, R::PixelLayout::Depth, R::PixelType::Float, &out.fundo, 4);
      out.imagem.assign(static_cast<size_t>(W * H * 4), 0);
      gpu.ReadPixels(fb, 0, 0, 0, W, H, R::PixelLayout::RGBA, R::PixelType::UByte, out.imagem.data(), 1);
      // ---- tela: copia a imagem e desenha um quadrado direto nela; alguns quadros ----
      gpu.GetDrawableSize(out.telaW, out.telaH);
      for (int quadro = 0; quadro < 3; ++quadro) {
        gpu.BindFramebuffer({}); gpu.SetViewport(0, 0, out.telaW, out.telaH);
        gpu.Clear(R::ClearColor | R::ClearDepth, 0.05f, 0.05f, 0.05f, 1.0f);
        gpu.Blit(fb, {}, 0, 0, W, H, 20, 15, 20 + W, 15 + H, R::BlitMask::Color, R::Filter::Nearest);
        gpu.BindFramebuffer({}); gpu.SetViewport(0, 0, out.telaW, out.telaH);
        gpu.SetDepthTest(false); gpu.SetCullMode(R::CullMode::None); gpu.SetBlend(R::BlendState::Alpha());
        ui.Use(); ui.SetVector2("uScreenSize", float(out.telaW), float(out.telaH));
        gpu.BindTexture(2, xad.GetHandle()); gpu.BindVertexInput(quad);
        retangulo(float(out.telaW - 44), 4, float(out.telaW - 4), 44, 1, 1, 1, 1);
        gpu.ResetState(); gpu.SetBlend(R::BlendState::Off());
        if (quadro == 2) {
          out.tela.assign(static_cast<size_t>(out.telaW * out.telaH * 4), 0);
          gpu.ReadPixels({}, -1, 0, 0, out.telaW, out.telaH, R::PixelLayout::RGBA, R::PixelType::UByte, out.tela.data(), 1);
        }
        gpu.Present();
      }
      { // sRGB como no OpenGL: mipmap mistura em linear (preto+branco = 187), copia (Blit) passa os bytes como estao (128)
        const unsigned char px2[16] = { 0,0,0,255, 255,255,255,255, 0,0,0,255, 255,255,255,255 };
        R::TextureDesc sd; sd.format = R::Format::SRGBA8; sd.width = 2; sd.height = 1; sd.data = px2; sd.rowAlignment = 1;
        R::TextureHandle st = gpu.CreateTexture(sd); gpu.GenerateMipmaps(st);
        R::TextureDesc ad = sd; ad.type = R::TextureType::Texture2DArray; ad.layers = 2;
        R::TextureHandle at = gpu.CreateTexture(ad); gpu.GenerateMipmaps(at);
        R::TextureDesc pd = sd; pd.width = 1; pd.data = nullptr;
        R::TextureHandle pt = gpu.CreateTexture(pd);
        R::FramebufferHandle f1 = gpu.CreateFramebuffer(), f2 = gpu.CreateFramebuffer(), f3 = gpu.CreateFramebuffer(), f4 = gpu.CreateFramebuffer();
        gpu.AttachColor(f1, 0, R::Attachment{ st, {}, 1, -1 });
        gpu.AttachColor(f2, 0, R::Attachment{ at, {}, 1, 1 });
        gpu.AttachColor(f3, 0, R::Attachment{ st, {}, 0, -1 });
        gpu.AttachColor(f4, 0, R::Attachment{ pt, {}, 0, -1 });
        gpu.Blit(f3, f4, 0, 0, 2, 1, 0, 0, 1, 1, R::BlitMask::Color, R::Filter::Linear);
        unsigned char p[4] = {};
        gpu.ReadPixels(f1, 0, 0, 0, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, p, 1); out.srgb[0] = p[0];
        gpu.ReadPixels(f2, 0, 0, 0, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, p, 1); out.srgb[1] = p[0];
        gpu.ReadPixels(f4, 0, 0, 0, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, p, 1); out.srgb[2] = p[0];
        for (R::FramebufferHandle* h : { &f1, &f2, &f3, &f4 }) gpu.DestroyFramebuffer(*h);
        for (R::TextureHandle* h : { &st, &at, &pt }) gpu.DestroyTexture(*h);
      }
      for (unsigned int e = gpu.PopError(); e != 0 && out.erros < 16; e = gpu.PopError()) ++out.erros;
      if (auto* vk = dynamic_cast<VK::VulkanDevice*>(&gpu)) {
        out.pipelines = vk->GetStats().pipelines; out.quadros = vk->GetStats().framesPresented;
        out.validacao = vk->GetContext().GetInfo().validation ? vk->GetContext().GetValidationMessages() : -1;
      }
      debug.Destroy(); linha.Destroy(); ui.Destroy(); xad.Destroy(); rt.Destroy();
      for (R::TextureHandle* h : { &cor, &prof }) gpu.DestroyTexture(*h);
      for (R::BufferHandle* h : { &vb, &ib, &gb, &qb }) gpu.DestroyBuffer(*h);
      for (R::VertexInputHandle* h : { &malha, &linhas, &quad }) gpu.DestroyVertexInput(*h);
      gpu.DestroyFramebuffer(fb);
      R::DestroyDevice();
      SDL_DestroyWindow(janela);
      return true;
    };
    // diferenca: pixels com algum canal diferente em mais de 16 (bordas de triangulo podem variar um pixel)
    auto comparar = [](const std::vector<unsigned char>& a, const std::vector<unsigned char>& b, double& media) {
      if (a.size() != b.size() || a.empty()) { media = 255; return 1.0; }
      size_t diferentes = 0; double soma = 0;
      for (size_t i = 0; i < a.size(); i += 4) {
        int maior = 0;
        for (int c = 0; c < 4; ++c) { const int d = std::abs(int(a[i + c]) - int(b[i + c])); maior = std::max(maior, d); soma += d; }
        if (maior > 16) ++diferentes;
      }
      media = soma / double(a.size());
      return double(diferentes) / double(a.size() / 4);
    };
    auto salvar = [](const char* nome, const std::vector<unsigned char>& rgba, int w, int h) {
      const char* pasta = SDL_getenv("VERTEX_TEST_IMAGES");
      if (!pasta || rgba.empty()) return;
      std::ofstream f(std::string(pasta) + "/" + nome, std::ios::binary);
      f << "P6\n" << w << " " << h << "\n255\n";
      for (int y = h - 1; y >= 0; --y) for (int x = 0; x < w; ++x) f.write(reinterpret_cast<const char*>(&rgba[(size_t(y) * w + x) * 4]), 3);   // PPM: linha 0 em cima
    };
    CHECK(SDL_InitSubSystem(SDL_INIT_VIDEO));
    Cena gl, vk;
    const bool temGL = desenhar(R::Backend::OpenGL, gl);
    const char* validacaoAntes = SDL_getenv("VERTEX_VULKAN_VALIDATION");
    if (!validacaoAntes) SDL_setenv_unsafe("VERTEX_VULKAN_VALIDATION", "1", 1);                 // camada de validacao, se instalada
    const bool temVK = desenhar(R::Backend::Vulkan, vk);
    if (!validacaoAntes) SDL_unsetenv_unsafe("VERTEX_VULKAN_VALIDATION");
    if (!temGL) std::cout << "45 sem OpenGL aqui (" << gl.erro << "), pulado\n";
    if (!temVK) {
      std::cout << "45 Vulkan: nao disponivel aqui (" << vk.erro << "), pulado\n";
      CHECK(!vk.erro.empty() && !R::IsReady());                                                // falha limpa: a engine pode cair para o OpenGL
    }
    if (temGL && temVK) {
      double mediaImg = 0, mediaTela = 0;
      const double difImg = comparar(gl.imagem, vk.imagem, mediaImg);
      const double difTela = comparar(gl.tela, vk.tela, mediaTela);
      salvar("gl_cena.ppm", gl.imagem, W, H); salvar("vk_cena.ppm", vk.imagem, W, H);
      salvar("gl_tela.ppm", gl.tela, gl.telaW, gl.telaH); salvar("vk_tela.ppm", vk.tela, vk.telaW, vk.telaH);
      std::printf("45 OpenGL x Vulkan: cena %.3f%% dos pixels diferentes (media %.3f), tela %.3f%% (media %.3f); profundidade %.5f x %.5f\n",
                  difImg * 100, mediaImg, difTela * 100, mediaTela, gl.profundidade, vk.profundidade);
      std::cout << "45 Vulkan: " << vk.programas << " programas da engine, " << vk.pipelines << " pipelines, " << vk.quadros << " quadros na tela, validacao: "
                << (vk.validacao < 0 ? std::string("camada nao instalada") : std::to_string(vk.validacao) + " mensagens") << "\n";
      CHECK(gl.programas == 3 && vk.programas == 3 && !vk.semSpirv.empty() && vk.semSpirv.find("VertexShaders.cmake") != std::string::npos);
      CHECK(difImg < 0.01 && mediaImg < 1.0);                                                  // mesma imagem
      CHECK(difTela < 0.01 && mediaTela < 1.0 && gl.telaW == vk.telaW && gl.telaH == vk.telaH); // tela: Vulkan vira a imagem certo
      CHECK(std::fabs(gl.profundidade - vk.profundidade) < 1e-3f && gl.profundidade > 0.5f && gl.profundidade < 1.0f);   // z de -1..1 virou 0..1 igual
      CHECK(std::fabs(gl.fundo - 1.0f) < 1e-6f && std::fabs(vk.fundo - 1.0f) < 1e-6f);
      CHECK(vk.pipelines >= 4 && vk.quadros == 3 && gl.erros == 0 && vk.erros == 0 && vk.validacao <= 0);
      std::cout << "45 sRGB: mipmap " << gl.srgb[0] << "/" << vk.srgb[0] << ", pilha " << gl.srgb[1] << "/" << vk.srgb[1] << ", copia " << gl.srgb[2] << "/" << vk.srgb[2] << " (OpenGL/Vulkan)\n";
      CHECK(std::abs(gl.srgb[0] - 187) <= 1 && std::abs(gl.srgb[1] - 187) <= 1 && std::abs(gl.srgb[2] - 128) <= 1);
      CHECK(gl.srgb[0] == vk.srgb[0] && gl.srgb[1] == vk.srgb[1] && gl.srgb[2] == vk.srgb[2]);
    }
#else
    std::cout << "45 Vulkan: compilado sem VERTEX_VULKAN, pulado\n";
#endif
    std::cout << "45 Vulkan etapa 2 (mesma cena no OpenGL e no Vulkan: cubos, arame, linhas, textura desenhada, interface, mipmaps, tela) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 46. Vulkan, etapa 3: o renderizador completo (o jogo de verdade) no OpenGL e no Vulkan, mesma imagem
    const int before = fails;
#ifdef VERTEX_VULKAN
    namespace R = ::Vertex::RHI;
    namespace fs = std::filesystem;
    // Por ultimo: o Engine faz SDL_Quit ao fechar.
    SDL_setenv_unsafe("VERTEX_FIXED_TIME", "1", 1);                                         // cada frame = 1/60 s nos dois
    auto jogar = [](R::Backend backend, const std::string& foto) {
      EngineConfig config;
      config.scenePath = "Assets/Scenes/visual.vscene";
      config.width = 640; config.height = 360; config.vsync = false; config.audio = false;
      config.exitAfterFrames = 12; config.screenshotPath = foto; config.saveSettingsOnExit = false;
      config.graphics = backend == R::Backend::Vulkan ? R::Preference::Vulkan : R::Preference::OpenGL;
      Engine engine;
      const bool ok = engine.Initialize(config);
      if (ok) engine.Run();
      engine.Shutdown();
      return ok;
    };
    const std::string fotoGL = (fs::temp_directory_path() / "vertex46_gl.png").string();
    const std::string fotoVK = (fs::temp_directory_path() / "vertex46_vk.png").string();
    fs::remove(fotoGL); fs::remove(fotoVK);
    const bool temGL = jogar(R::Backend::OpenGL, fotoGL);
    bool temVK = false;
    {
      // Vulkan existe aqui? (mesma checagem que a engine faz ao abrir)
      SDL_InitSubSystem(SDL_INIT_VIDEO);
      ::Vertex::RHI::Vulkan::ContextInfo info; std::string erro;
      temVK = ::Vertex::RHI::Vulkan::Probe(::Vertex::RHI::Vulkan::ContextOptions{}, info, erro);
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
      if (!temVK) std::cout << "46 Vulkan: nao disponivel aqui (" << erro << "), pulado\n";
    }
    if (temVK) CHECK(jogar(R::Backend::Vulkan, fotoVK));
    if (temGL && temVK) {
      SDL_Surface* a = IMG_Load(fotoGL.c_str());
      SDL_Surface* b = IMG_Load(fotoVK.c_str());
      CHECK(a && b);
      if (a && b) {
        SDL_Surface* ca = SDL_ConvertSurface(a, SDL_PIXELFORMAT_RGBA32);
        SDL_Surface* cb = SDL_ConvertSurface(b, SDL_PIXELFORMAT_RGBA32);
        CHECK(ca && cb && ca->w == cb->w && ca->h == cb->h && ca->w == 640);
        if (ca && cb && ca->w == cb->w && ca->h == cb->h) {
          size_t diferentes = 0, total = size_t(ca->w) * ca->h; double soma = 0;
          for (int y = 0; y < ca->h; ++y) {
            const unsigned char* pa = static_cast<const unsigned char*>(ca->pixels) + y * ca->pitch;
            const unsigned char* pb = static_cast<const unsigned char*>(cb->pixels) + y * cb->pitch;
            for (int x = 0; x < ca->w * 4; x += 4) {
              int maior = 0;
              for (int c = 0; c < 3; ++c) { const int d = std::abs(int(pa[x + c]) - int(pb[x + c])); maior = std::max(maior, d); soma += d; }
              if (maior > 16) ++diferentes;
            }
          }
          const double dif = double(diferentes) / double(total), media = soma / double(total * 3);
          std::printf("46 jogo (visual.vscene: luzes, sombras, ceu, nevoa, particulas, pos): %.3f%% dos pixels diferentes, media %.3f\n", dif * 100, media);
          CHECK(dif < 0.005 && media < 1.0);
        }
        SDL_DestroySurface(ca); SDL_DestroySurface(cb);
      }
      if (a) SDL_DestroySurface(a);
      if (b) SDL_DestroySurface(b);
    }
    SDL_unsetenv_unsafe("VERTEX_FIXED_TIME");
#else
    std::cout << "46 Vulkan: compilado sem VERTEX_VULKAN, pulado\n";
#endif
    std::cout << "46 Vulkan etapa 3 (o jogo inteiro desenhado pelo OpenGL e pelo Vulkan) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 47. Vulkan, etapa 4: escolha automatica, volta para o OpenGL e a interface (Dear ImGui) desenhada pelo Vulkan
    const int before = fails;
    namespace R = ::Vertex::RHI;
    R::Preference pref = R::Preference::Auto;
    CHECK(R::ParsePreferenceFlag("--gl", pref) && pref == R::Preference::OpenGL);
    CHECK(R::ParsePreferenceFlag("--vulkan", pref) && pref == R::Preference::Vulkan);
    CHECK(R::ParsePreferenceFlag("--auto", pref) && pref == R::Preference::Auto && !R::ParsePreferenceFlag("--scene", pref));
    const std::vector<R::Backend> ordem = R::BackendOrder(R::Preference::Auto);
#ifdef VERTEX_VULKAN
    CHECK(ordem.size() == 2 && ordem[0] == R::Backend::Vulkan && ordem[1] == R::Backend::OpenGL);   // tenta o Vulkan primeiro
#else
    CHECK(ordem.size() == 1 && ordem[0] == R::Backend::OpenGL);
#endif
    CHECK(R::BackendOrder(R::Preference::OpenGL).size() == 1);
    SDL_setenv_unsafe("VERTEX_BACKEND", "gl", 1);
    CHECK(R::ApplyEnvironment(R::Preference::Auto) == R::Preference::OpenGL);
    SDL_unsetenv_unsafe("VERTEX_BACKEND");
    CHECK(R::ApplyEnvironment(R::Preference::Vulkan) == R::Preference::Vulkan);
    CHECK(SDL_InitSubSystem(SDL_INIT_VIDEO));
    { // maquina sem Vulkan: o automatico abre com OpenGL (driver falso)
      const char* antes = SDL_getenv("VK_ICD_FILENAMES");
      const std::string guardado = antes ? antes : "";
      SDL_setenv_unsafe("VK_ICD_FILENAMES", "/nao/existe/icd_falso.json", 1);
      Renderer r;
      SDL_Window* w = r.CreateWindowAndDevice("47", 320, 240, SDL_WINDOW_HIDDEN, R::Preference::Auto);
      CHECK(w && R::IsReady() && R::Get().GetBackend() == R::Backend::OpenGL);
#ifdef VERTEX_VULKAN
      CHECK(!r.GetFallbackReason().empty());
#endif
      std::cout << "47 sem Vulkan: abriu com " << (R::IsReady() ? R::BackendName(R::Get().GetBackend()) : "nada") << " (motivo: " << r.GetFallbackReason() << ")\n";
      r.Shutdown();
      if (w) SDL_DestroyWindow(w);
      if (antes) SDL_setenv_unsafe("VK_ICD_FILENAMES", guardado.c_str(), 1); else SDL_unsetenv_unsafe("VK_ICD_FILENAMES");
    }
#ifdef VERTEX_VULKAN
    { // com Vulkan: o automatico escolhe ele e a interface desenha na tela, com uma imagem da engine
      Renderer r;
      SDL_Window* w = r.CreateWindowAndDevice("47", 480, 320, SDL_WINDOW_HIDDEN, R::Preference::Auto);
      CHECK(w != nullptr);
      if (w && R::IsReady() && R::Get().GetBackend() == R::Backend::Vulkan) {
        ::Vertex::DebugUI ui;
        ui.SetLayoutFile((std::filesystem::temp_directory_path() / "vertex47_layout.ini").string());
        ui.SetAutoDockSpace(false);
        CHECK(ui.Initialize(w, nullptr));
        ui.SetVisible(true);
        Texture vermelha; CHECK(vermelha.CreateSolidColor(255, 0, 0));
        const std::uintptr_t id = vermelha.GetID();
        CHECK(id != 0 && id != vermelha.GetHandle().id);                                        // virou um descriptor set do ImGui (64 bits)
        int sw = 0, sh = 0; R::Get().GetDrawableSize(sw, sh);
        std::vector<unsigned char> tela(static_cast<size_t>(sw) * sh * 4, 0);
        for (int quadro = 0; quadro < 3; ++quadro) {
          r.BeginFrame(::Vertex::Vector3(0.0f, 0.0f, 0.0f));
          ui.BeginFrame();
          ImGui::SetNextWindowPos(ImVec2(10, 10)); ImGui::SetNextWindowSize(ImVec2(220, 160));
          ImGui::Begin("Teste Vulkan");
          ImGui::Text("Interface no Vulkan");
          ImGui::Image(static_cast<ImTextureID>(id), ImVec2(64, 64));
          ImGui::End();
          ui.EndFrame();
          if (quadro == 2) R::Get().ReadPixels({}, -1, 0, 0, sw, sh, R::PixelLayout::RGBA, R::PixelType::UByte, tela.data(), 1);
          r.EndFrame();
        }
        size_t vermelhos = 0, janela = 0;
        for (size_t i = 0; i < tela.size(); i += 4) {
          if (tela[i] > 200 && tela[i + 1] < 40 && tela[i + 2] < 40) ++vermelhos;                 // a imagem 64x64
          else if (tela[i] + tela[i + 1] + tela[i + 2] > 30) ++janela;                           // a janela do ImGui
        }
        std::cout << "47 interface no Vulkan: " << vermelhos << " pixels da imagem vermelha, " << janela << " da janela\n";
        CHECK(vermelhos >= 64 * 64 * 9 / 10 && vermelhos <= 64 * 64 * 11 / 10 && janela > 10000);
        vermelha.Destroy();
        ui.Shutdown();
        CHECK(R::Get().PopError() == 0);
      } else {
        std::cout << "47 Vulkan: nao disponivel aqui, so a volta para o OpenGL foi testada\n";
      }
      r.Shutdown();
      if (w) SDL_DestroyWindow(w);
    }
#endif
    std::cout << "47 Vulkan etapa 4 (escolha automatica, volta para o OpenGL, interface no Vulkan) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 48. Frustum culling (nao desenha o que esta fora da camera) e malhas divididas entre copias
    const int before = fails;
    using ::Vertex::Frustum; using ::Vertex::Matrix4; using ::Vertex::Vector3;
    const Frustum f = Frustum::FromMatrix(Matrix4::Perspective(1.0f, 1.0f, 0.1f, 100.0f) * Matrix4::LookAt(Vector3(0, 0, 0), Vector3(0, 0, -1), Vector3(0, 1, 0)));
    CHECK(f.IntersectsBox({ -1, -1, -11 }, { 1, 1, -9 }));            // na frente
    CHECK(!f.IntersectsBox({ -1, -1, 9 }, { 1, 1, 11 }));             // atras
    CHECK(!f.IntersectsBox({ 50, -1, -11 }, { 52, 1, -9 }));          // longe para o lado
    CHECK(!f.IntersectsBox({ -1, -1, -300 }, { 1, 1, -150 }));        // depois do limite de distancia
    CHECK(f.IntersectsBox({ -200, -1, -50 }, { 200, 1, -40 }));       // grande, atravessando a tela
    CHECK(f.IntersectsSphere({ 0, 0, -50 }, 1.0f) && !f.IntersectsSphere({ 0, 0, 5 }, 1.0f));
    Vector3 bmin, bmax;                                               // caixa girada 45 graus fica maior
    Frustum::TransformBox(Matrix4::Translation({ 10, 0, 0 }) * Matrix4::RotationY(0.785398f), { -1, -1, -1 }, { 1, 1, 1 }, bmin, bmax);
    CHECK(std::fabs(bmax.x - (10.0f + std::sqrt(2.0f))) < 1e-3f && std::fabs(bmin.x - (10.0f - std::sqrt(2.0f))) < 1e-3f && std::fabs(bmax.y - 1.0f) < 1e-4f);

    namespace R = ::Vertex::RHI;
    CHECK(SDL_InitSubSystem(SDL_INIT_VIDEO));
    Renderer r;
    SDL_Window* w = r.CreateWindowAndDevice("48", 320, 240, SDL_WINDOW_HIDDEN, R::Preference::OpenGL);
    CHECK(w != nullptr);
    if (w) {
      Scene s;
      GameObject& chao = s.CreateGameObject("Chao"); chao.SetPrimitive(MeshSource::Plane(200.0f));
      for (int x = 0; x < 20; ++x) for (int z = 0; z < 20; ++z) {
        GameObject& c = s.CreateGameObject("Cubo");
        c.SetPrimitive(MeshSource::Cube());
        c.GetTransform().SetPosition({ (x - 10) * 4.0f, 0.5f, (z - 10) * 4.0f });
      }
      s.GetCamera().SetPosition({ 0, 3, 0 });
      s.GetCamera().LookAt({ 30, 1, 0 });                                     // olhando para um lado: muitos cubos ficam atras
      s.GetCamera().SetAspectRatio(320.0f / 240.0f);
      CHECK(s.InitializeRenderer(r));
      std::cout << "48 malhas: " << r.GetSharedMeshReferences() << " objetos usando " << r.GetSharedMeshCount() << " malhas na placa\n";
      CHECK(r.GetSharedMeshCount() == 2 && r.GetSharedMeshReferences() == 401);   // 400 cubos + chao = 2 malhas
      int sw = 0, sh = 0; R::Get().GetDrawableSize(sw, sh);
      std::vector<unsigned char> com(static_cast<size_t>(sw) * sh * 4), sem(com.size());
      int desenhados[2] = {}, cortados = 0, sombrasCortadas = 0;
      for (int pass = 0; pass < 2; ++pass) {
        r.SetFrustumCulling(pass == 0);
        for (int quadro = 0; quadro < 2; ++quadro) {
          r.BeginFrame(Vector3(0.3f, 0.4f, 0.6f));
          s.Render(r);
          if (quadro == 1) {
            desenhados[pass] = r.GetStats().objectsRendered;
            if (pass == 0) { cortados = r.GetStats().objectsCulled; sombrasCortadas = r.GetStats().shadowCastersCulled; }
            R::Get().ReadPixels({}, -1, 0, 0, sw, sh, R::PixelLayout::RGBA, R::PixelType::UByte, (pass == 0 ? com : sem).data(), 1);
          }
          r.EndFrame();
        }
      }
      r.SetFrustumCulling(true);
      std::cout << "48 culling: " << desenhados[0] << " desenhados e " << cortados << " cortados (sem culling: " << desenhados[1]
                << "); sombras: " << sombrasCortadas << " cortados\n";
      CHECK(cortados >= 150 && desenhados[0] + cortados == desenhados[1] && desenhados[0] > 10);
      CHECK(com == sem);                                                       // mesma imagem, pixel por pixel
      // Malha mexida num objeto: ele ganha a sua; o resto continua dividindo.
      GameObject* mexido = s.GetGameObject(5);
      CHECK(mexido && mexido->GetMesh());
      if (mexido && mexido->GetMesh()) {
        Vector3 omin, omax;
        CHECK(mexido->GetLocalBounds(omin, omax));
        std::vector<::Vertex::Vertex> v = mexido->GetMesh()->GetVertices();
        for (auto& vertex : v) vertex.position.y *= 2.0f;
        mexido->GetMesh()->SetVertices(v);
        mexido->MarkMeshDirty();
        Vector3 lmin, lmax;
        CHECK(mexido->GetLocalBounds(lmin, lmax) && std::fabs(lmax.y - 2.0f * omax.y) < 1e-4f && lmax.y > 0.0f);   // caixa refeita com a malha nova
        r.BeginFrame(Vector3(0, 0, 0)); s.Render(r); r.EndFrame();      // o Render reenvia o que mudou
        CHECK(r.GetSharedMeshCount() == 3 && r.GetSharedMeshReferences() == 401);
      }
      CHECK(s.DestroyGameObject(s.GetGameObject(7)));
      s.Update(0.0f);                                                         // remove de verdade no fim do quadro
      r.BeginFrame(Vector3(0, 0, 0)); s.Render(r); r.EndFrame();
      CHECK(r.GetSharedMeshReferences() == 400);
      s.Clear();
      CHECK(r.GetSharedMeshCount() == 0 && r.GetSharedMeshReferences() == 0); // a ultima copia leva os buffers
      r.Shutdown();
      SDL_DestroyWindow(w);
    }
    std::cout << "48 frustum culling e malhas divididas (planos, caixa girada, 400 cubos, mesma imagem, malha mexida, apagar) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 49. Versao nos arquivos: conversao automatica, arquivo mais novo e copia do original
    const int before = fails;
    namespace FV = ::Vertex::FileVersion;
    namespace fs = std::filesystem;
    // Conversoes de um formato de teste: 1 -> 2 renomeia, 2 -> 3 acrescenta.
    FV::RegisterMigration("teste-formato", 1, [](FV::Json& j) { j["alcance"] = j.value("range", 0); j.erase("range"); }, "'range' virou 'alcance'");
    FV::RegisterMigration("teste-formato", 2, [](FV::Json& j) { j["cor"] = "branco"; }, "cor nova, branca");
    FV::Json antigo = FV::Json::parse(R"({"format":"teste-formato","range":7})");               // sem "version": formato 1
    FV::Result r = FV::Upgrade("teste-formato", antigo, 3);
    CHECK(r.ok && r.upgraded && r.fileVersion == 1 && r.steps.size() == 2 && antigo["version"] == 3);
    CHECK(antigo["alcance"] == 7 && !antigo.contains("range") && antigo["cor"] == "branco");
    CHECK(FV::Describe("teste-formato", r, "x").find("convertido do formato 1 para o 3") != std::string::npos);
    FV::Json atual = FV::Json::parse(R"({"format":"teste-formato","version":3,"alcance":2})");
    r = FV::Upgrade("teste-formato", atual, 3);
    CHECK(r.ok && !r.upgraded && !r.newer && atual["alcance"] == 2);
    FV::Json novo = FV::Json::parse(R"({"format":"teste-formato","version":7,"engine":"9.9.0"})");
    r = FV::Upgrade("teste-formato", novo, 3);
    CHECK(r.ok && r.newer && r.savedBy == "9.9.0" && !r.upgraded);                               // mais novo: abre com aviso
    FV::RegisterMigration("teste-buraco", 1, [](FV::Json&) {}, "so a primeira");
    FV::Json buraco = FV::Json::parse(R"({"version":1})");
    r = FV::Upgrade("teste-buraco", buraco, 3);
    CHECK(!r.ok && r.error.find("do formato 2 para 3") != std::string::npos);                    // falta a 2 -> 3: recusa
    FV::Json carimbo = FV::Json::parse(R"({"nome":"a","version":1})");
    FV::Stamp(carimbo, "vertex-scene");
    CHECK(carimbo.begin().key() == "format" && carimbo["version"] == FV::CurrentVersion("vertex-scene") && carimbo["engine"] == std::string(::Vertex::EngineVersion) && carimbo["nome"] == "a");
    CHECK(FV::CurrentVersion("vertex-scene") >= 1 && FV::CurrentVersion("vertex-project") >= 1 && FV::CurrentVersion("nao-existe") == 0);

    // Cena de verdade: a engine grava format/version/engine no topo.
    const fs::path pasta = fs::temp_directory_path() / "vertex_versao";
    fs::remove_all(pasta); fs::create_directories(pasta);
    struct SemAssets : AssetProvider { Texture* LoadTexture(const std::string&) override { return nullptr; } const Model* LoadModel(const std::string&) override { return nullptr; } } nada;
    Scene a; a.CreateGameObject("Caixa").SetPrimitive(MeshSource::Cube());
    const std::string texto = SceneSerializer::SaveSceneToString(a);
    CHECK(texto.find("\"format\"") < texto.find("\"version\"") && texto.find("\"version\"") < texto.find("\"engine\"") && texto.find("\"engine\"") < texto.find("\"environment\""));
    // Cena de uma engine mais nova: abre, e ao salvar o original fica guardado.
    std::string futuro = texto;
    futuro.replace(futuro.find("\"version\": 1"), std::strlen("\"version\": 1"), "\"version\": 99");
    const std::string arquivo = (pasta / "futuro.vscene").string();
    { std::ofstream f(arquivo, std::ios::binary); f << futuro; }
    Scene b; CHECK(SceneSerializer::LoadScene(b, arquivo, nada) && b.FindGameObject("Caixa"));
    CHECK(FV::ReadFileVersion(arquivo) == 99);
    CHECK(SceneSerializer::SaveScene(b, arquivo));
    CHECK(fs::exists(arquivo + ".v99.bak") && FV::ReadFileVersion(arquivo + ".v99.bak") == 99 && FV::ReadFileVersion(arquivo) == FV::CurrentVersion("vertex-scene"));
    CHECK(SceneSerializer::SaveScene(b, arquivo));                                               // agora e da versao atual: sem nova copia
    int copias = 0; for (auto& e : fs::directory_iterator(pasta)) copias += e.path().extension() == ".bak";
    CHECK(copias == 1);
    // Cena antiga sem "engine" (como as de antes): abre normal, sem copia.
    std::string semEngine = texto; { const size_t i = semEngine.find("  \"engine\""); semEngine.erase(i, semEngine.find('\n', i) - i + 1); }
    Scene c; CHECK(SceneSerializer::LoadSceneFromString(c, semEngine, nada) && c.FindGameObject("Caixa"));
    // Projeto de uma engine mais nova: o editor sabe e guarda o original ao salvar.
    using VertexEditor::EditorProject; EditorProject proj; std::string erro;
    CHECK(EditorProject::Create(pasta.string(), "Jogo", proj, erro));
    { std::ifstream in(proj.FilePath()); std::stringstream t; t << in.rdbuf(); std::string j = t.str();
      CHECK(j.find("\"engine\"") != std::string::npos);
      j.replace(j.find("\"version\": 1"), std::strlen("\"version\": 1"), "\"version\": 5");
      std::ofstream out(proj.FilePath(), std::ios::binary); out << j; }
    EditorProject aberto; CHECK(EditorProject::Open(proj.root, aberto, erro));
    CHECK(aberto.newerFormat && aberto.fileVersion == 5 && aberto.savedBy == std::string(::Vertex::EngineVersion));
    CHECK(aberto.Save(erro) && fs::exists(aberto.FilePath() + ".v5.bak"));
    fs::remove_all(pasta);
    std::cout << "49 versao nos arquivos (conversao 1->2->3, arquivo mais novo, conversao faltando, carimbo, cena e projeto com copia do original; engine " << ::Vertex::EngineVersion << ") " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 50. Salvamento automatico: session.lock, copias, o que vale recuperar, outro editor aberto
    const int before = fails;
    namespace fs = std::filesystem;
    using VertexEditor::Autosave;
    using VertexEditor::RecoveryEntry;
    const fs::path pasta = fs::temp_directory_path() / "vertex_autosave";
    fs::remove_all(pasta); fs::create_directories(pasta / "Scenes");
    const std::string root = pasta.generic_string();
    auto ler = [](const fs::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream t; t << f.rdbuf(); return t.str(); };

    Autosave a;
    CHECK(a.BeginSession(root) && a.InSession() && fs::exists(Autosave::LockPath(root)));
    CHECK(ler(Autosave::LockPath(root)).find(std::to_string(Autosave::CurrentProcess())) != std::string::npos);
    CHECK(Autosave::FileNameFor("Scenes/fase/um.vscene") == "Scenes_fase_um.vscene" && Autosave::FileNameFor("") == "_cena_nova.vscene");
    // O relogio: 3 minutos.
    CHECK(!a.Tick(100.0f, 3.0f) && a.Tick(81.0f, 3.0f) && !Autosave().Tick(1000.0f, 3.0f));
    a.ResetTimer(); CHECK(!a.Tick(1000.0f, 0.0f));                                                   // 0 = desligado

    // Cena salva antes, alteracoes depois: a copia e mais nova -> vale recuperar.
    { std::ofstream f(pasta / "Scenes/main.vscene"); f << "{\"objects\":[]}"; }
    fs::last_write_time(pasta / "Scenes/main.vscene", fs::file_time_type::clock::now() - std::chrono::hours(1));
    CHECK(a.Write("Scenes/main.vscene", "{\"objects\":[1]}") && a.LastSave() > 0);
    CHECK(a.Write("", "{\"nova\":true}"));                                                            // cena que nunca foi salva
    CHECK(!fs::exists(fs::path(Autosave::Folder(root)) / "Scenes_main.vscene.tmp"));                  // gravou e renomeou
    std::vector<RecoveryEntry> lista = Autosave::FindRecoverable(root);
    CHECK(lista.size() == 2u);
    const RecoveryEntry* main = nullptr; const RecoveryEntry* nova = nullptr;
    for (const RecoveryEntry& e : lista) { if (e.scene == "Scenes/main.vscene") main = &e; if (e.scene.empty()) nova = &e; }
    CHECK(main && nova && ler(main->autosaveFile) == "{\"objects\":[1]}" && ler(nova->autosaveFile) == "{\"nova\":true}" && main->engine == std::string(::Vertex::EngineVersion));

    // "Queda": a sessao some sem apagar as copias; quem abre de novo as encontra.
    a.EndSession(false);
    CHECK(!fs::exists(Autosave::LockPath(root)) && Autosave::FindRecoverable(root).size() == 2u);

    // A cena foi salva depois da copia: a copia nao tem nada a mais e sai.
    { std::ofstream f(pasta / "Scenes/main.vscene"); f << "{\"objects\":[1,2]}"; }
    fs::last_write_time(pasta / "Scenes/main.vscene", fs::file_time_type::clock::now() + std::chrono::minutes(5));
    lista = Autosave::FindRecoverable(root);
    CHECK(lista.size() == 1u && lista[0].scene.empty() && !fs::exists(fs::path(Autosave::Folder(root)) / "Scenes_main.vscene"));

    // session.lock de um editor que caiu (processo que nao existe mais): abre normal.
    { std::ofstream f(Autosave::LockPath(root)); f << "{\"pid\": 2147483000}"; }
    Autosave b;
    CHECK(!Autosave::ProcessAlive(2147483000) && b.BeginSession(root) && !b.OtherEditorRunning());
    b.Remove(""); CHECK(Autosave::FindRecoverable(root).empty());                                      // salvou ou descartou
    b.EndSession(true);
    // session.lock de um editor que ainda esta rodando: nao comeca, nao apaga nada.
    { std::ofstream f(Autosave::LockPath(root)); f << "{\"pid\": " << Autosave::CurrentProcess() + 0 << "}"; }
    Autosave c; CHECK(c.BeginSession(root));                                                          // o mesmo processo pode reabrir
    c.EndSession(true);
#if !defined(_WIN32)
    { std::ofstream f(Autosave::LockPath(root)); f << "{\"pid\": " << static_cast<long long>(getppid()) << "}"; }
    Autosave d;
    CHECK(Autosave::ProcessAlive(getppid()) && !d.BeginSession(root) && d.OtherEditorRunning() && !d.InSession() && !d.Write("x.vscene", "{}"));
#endif
    // Fechar direito: sem session.lock e sem copias.
    Autosave e; fs::remove(Autosave::LockPath(root));
    CHECK(e.BeginSession(root) && e.Write("Scenes/main.vscene", "{}"));
    e.EndSession(true);
    CHECK(!fs::exists(Autosave::LockPath(root)) && !fs::exists(Autosave::Folder(root)) && Autosave::FindRecoverable(root).empty());
    CHECK(Autosave::FormatTime(0).size() == 11u);
    fs::remove_all(pasta);
    std::cout << "50 salvamento automatico (session.lock, copia gravada sem .tmp, cena salva depois apaga a copia, queda, editor que caiu, outro editor aberto, fechar direito) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 51. Aprender: leitor dos guias (Markdown), guias e imagens existentes, modelos de projeto
    const int before = fails;
    namespace fs = std::filesystem;
    using VertexEditor::GuideDocument;
    using VertexEditor::GuideBlock;
    using K = VertexEditor::GuideBlock::Kind;
    const GuideDocument d = GuideDocument::Parse(
        "# Titulo\n\nUm **negrito** e `codigo` com [link](Outro.md)\ncontinua aqui.\n\n- item um\n  continua\n- item dois\n1. primeiro\n2. segundo\n\n"
        "```lua\nlocal x = 1\n\nprint(x)\n```\n| A | B |\n| --- | --- |\n| `a|b` | 2 |\n| 3 |\n\n> nota\n\n![Legenda](img/foto.png)\n---\n### Fim *agora*\n");
    CHECK(d.title == "Titulo" && d.blocks.size() == 12u);
    if (d.blocks.size() == 12u)
    {
        CHECK(d.blocks[0].kind == K::Heading && d.blocks[0].level == 1);
        CHECK(d.blocks[1].kind == K::Paragraph && d.blocks[1].text == "Um negrito e codigo com link continua aqui." &&
              d.blocks[1].links.size() == 1u && d.blocks[1].links[0].target == "Outro.md" && d.blocks[1].links[0].text == "link");
        CHECK(d.blocks[2].kind == K::Bullet && d.blocks[2].text == "item um continua" && d.blocks[3].text == "item dois");
        CHECK(d.blocks[4].kind == K::Numbered && d.blocks[4].level == 1 && d.blocks[5].level == 2 && d.blocks[5].text == "segundo");
        CHECK(d.blocks[6].kind == K::Code && d.blocks[6].language == "lua" && d.blocks[6].text == "local x = 1\n\nprint(x)");
        CHECK(d.blocks[7].kind == K::Table && d.blocks[7].rows.size() == 3u && d.blocks[7].rows[1][0] == "a|b" && d.blocks[7].rows[2].size() == 2u);
        CHECK(d.blocks[8].kind == K::Quote && d.blocks[8].text == "nota");
        CHECK(d.blocks[9].kind == K::Image && d.blocks[9].image == "img/foto.png" && d.blocks[9].text == "Legenda");
        CHECK(d.blocks[10].kind == K::Rule && d.blocks[11].kind == K::Heading && d.blocks[11].level == 3 && d.blocks[11].text == "Fim agora");
    }
    CHECK(GuideDocument::Parse("### Fim *agora*").blocks[0].text == "Fim agora" && GuideDocument::Parse("2 * 3 = 6").blocks[0].text == "2 * 3 = 6");
    CHECK(GuideDocument::Parse("```\nsem fim").blocks.size() == 1u);                                    // bloco sem fechar nao some

    // Todos os guias da lista existem, abrem, e o que eles citam (imagens, outros guias) existe.
    int guias = 0, imagens = 0, links = 0;
    std::string faltando;
    for (const VertexEditor::GuideEntry& g : VertexEditor::Guides())
    {
        const std::string path = ::Vertex::FileSystem::ResolvePath(std::string("docs/") + g.file);
        std::string text;
        if (!::Vertex::FileSystem::ReadTextFile(path, text)) { faltando += std::string(" ") + g.file; continue; }
        const GuideDocument doc = GuideDocument::Parse(text);
        if (doc.title.empty() || doc.blocks.size() < 5u) { faltando += std::string(" ") + g.file + "(vazio)"; continue; }
        ++guias;
        const fs::path folder = fs::path(path).parent_path();
        for (const GuideBlock& b : doc.blocks)
        {
            if (b.kind == K::Image) { ++imagens; if (!fs::exists(folder / b.image)) faltando += " " + b.image; }
            for (const VertexEditor::GuideLink& l : b.links)
            {
                std::string target = l.target.substr(0, l.target.find('#'));
                if (target.size() < 3 || target.compare(target.size() - 3, 3, ".md") != 0 || target.find("://") != std::string::npos) continue;
                ++links;
                if (!fs::exists(folder / target)) faltando += " " + target;
            }
        }
    }
    CHECK(faltando.empty() && guias == static_cast<int>(VertexEditor::Guides().size()) && guias >= 15 && imagens >= 5);
    if (!faltando.empty()) std::cout << "   faltando:" << faltando << "\n";
    const GuideDocument tutorial = [] { std::string t; ::Vertex::FileSystem::ReadTextFile(::Vertex::FileSystem::ResolvePath("docs/Tutorial.md"), t); return GuideDocument::Parse(t); }();
    CHECK(tutorial.Headings().size() >= 10u && tutorial.title.find("primeiro jogo") != std::string::npos);

    // Modelos de projeto: as cenas de cada um existem na engine.
    int modelos = 0;
    for (const VertexEditor::ProjectTemplate& t : VertexEditor::ProjectTemplates())
    {
        bool ok = true;
        for (const char* scene : t.scenes) ok = ok && fs::exists(::Vertex::FileSystem::ResolvePath(scene));
        modelos += ok;
    }
    CHECK(modelos == static_cast<int>(VertexEditor::ProjectTemplates().size()) && modelos >= 8);
    std::cout << "51 aprender (leitor de Markdown: titulos, listas, codigo, tabela, imagem, links; " << guias << " guias, " << imagens << " imagens, "
              << links << " links entre guias; " << modelos << " modelos de projeto) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 52. OpenGL ES 3.0 (celular): escolha, arame com linhas, pixels RGB/Red, profundidade, borda; o jogo igual ao OpenGL
    const int before = fails;
    namespace R = ::Vertex::RHI;
    namespace fs = std::filesystem;
    R::Preference pref = R::Preference::Auto;
    CHECK(R::ParsePreferenceFlag("--gles", pref) && pref == R::Preference::OpenGLES && std::string(R::PreferenceName(pref)) == "OpenGL ES");
    CHECK(R::BackendOrder(R::Preference::OpenGLES).size() == 1 && R::BackendOrder(R::Preference::OpenGLES)[0] == R::Backend::OpenGLES);
    CHECK(R::IsBackendCompiled(R::Backend::OpenGLES) && std::string(R::BackendName(R::Backend::OpenGLES)) == "OpenGL ES 3.0");
    SDL_setenv_unsafe("VERTEX_BACKEND", "gles", 1);
    CHECK(R::ApplyEnvironment(R::Preference::Auto) == R::Preference::OpenGLES);
    SDL_unsetenv_unsafe("VERTEX_BACKEND");

    SDL_Window* window = nullptr;
    if (SDL_InitSubSystem(SDL_INIT_VIDEO))
      window = SDL_CreateWindow("gles", 64, 64, static_cast<SDL_WindowFlags>(R::PrepareWindow(R::Backend::OpenGLES)) | SDL_WINDOW_HIDDEN);
    if (!window || !R::CreateDevice(R::Backend::OpenGLES, window)) {
      std::cout << "52 OpenGL ES: nao disponivel aqui (" << R::GetLastError() << "), pulado\n";
    } else {
      R::Device& gpu = R::Get();
      CHECK(gpu.GetBackend() == R::Backend::OpenGLES && gpu.GetInfo().version.find("OpenGL ES") != std::string::npos);
      // Alvo 64x64 com profundidade (Depth24 sem pixels: o ES pede UNSIGNED_INT)
      R::TextureDesc cd; cd.width = cd.height = 64;
      R::TextureHandle cor = gpu.CreateTexture(cd);
      R::TextureDesc dd; dd.width = dd.height = 64; dd.format = R::Format::Depth24;
      R::TextureHandle prof = gpu.CreateTexture(dd);
      R::SamplerState borda; borda.wrapU = borda.wrapV = R::Wrap::ClampToBorder; borda.whiteBorder = true;
      gpu.SetSampler(prof, borda);
      R::FramebufferHandle fb = gpu.CreateFramebuffer();
      gpu.AttachColor(fb, 0, R::Attachment{ cor, {}, 0, -1 });
      gpu.AttachDepth(fb, R::Attachment{ prof, {}, 0, -1 }, false);
      gpu.SetColorTargets(fb, 1);
      CHECK(cor && prof && gpu.IsFramebufferComplete(fb));
      // Alvo HDR (RGBA16F) tambem desenhavel
      R::TextureDesc hd; hd.width = hd.height = 4; hd.format = R::Format::RGBA16F;
      R::TextureHandle hdr = gpu.CreateTexture(hd);
      R::FramebufferHandle fbh = gpu.CreateFramebuffer();
      gpu.AttachColor(fbh, 0, R::Attachment{ hdr, {}, 0, -1 });
      CHECK(gpu.IsFramebufferComplete(fbh));
      // Textura com pixels RGB (3 bytes por pixel): o ES nao aceita em RGBA8, vai como RGB8
      const unsigned char rgb[12] = { 255,0,0,  0,255,0,  0,0,255,  255,255,255 };
      R::TextureDesc td; td.width = td.height = 2; td.data = rgb; td.dataLayout = R::PixelLayout::RGB; td.rowAlignment = 1;
      R::TextureHandle trgb = gpu.CreateTexture(td);
      R::FramebufferHandle fbt = gpu.CreateFramebuffer();
      gpu.AttachColor(fbt, 0, R::Attachment{ trgb, {}, 0, -1 });
      unsigned char p4[4] = {};
      gpu.ReadPixels(fbt, 0, 1, 0, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, p4, 1);
      CHECK(trgb && p4[0] == 0 && p4[1] == 255 && p4[2] == 0 && p4[3] == 255);
      // Triangulo grande: cheio e depois em arame (o ES nao tem glPolygonMode)
      const char* vs = "#version 330 core\nlayout(location=0) in vec2 aPos; void main(){ gl_Position = vec4(aPos, 0.0, 1.0); }\n";
      const char* fsrc = "#version 330 core\nuniform vec4 uCor; out vec4 o; void main(){ o = uCor; }\n";
      std::string log;
      R::ProgramHandle prog = gpu.CreateProgram(vs, fsrc, "es", log);
      CHECK(prog && log.empty());
      const float tri[6] = { -0.9f,-0.9f,  0.9f,-0.9f,  0.0f,0.9f };
      const unsigned int idx[3] = { 0, 1, 2 };
      R::BufferHandle vb = gpu.CreateBuffer(R::BufferType::Vertex, sizeof(tri), tri, R::BufferUsage::Static);
      R::BufferHandle ib = gpu.CreateBuffer(R::BufferType::Index, sizeof(idx), idx, R::BufferUsage::Static);
      const R::VertexAttribute pos{ 0, 2, R::AttributeType::Float, false, 8, 0 };
      R::VertexInputDesc in; in.vertexBuffer = vb; in.indexBuffer = ib; in.attributes = &pos; in.attributeCount = 1;
      R::VertexInputHandle mesh = gpu.CreateVertexInput(in);
      gpu.BindFramebuffer(fb); gpu.SetViewport(0, 0, 64, 64);
      gpu.SetDepthTest(false); gpu.SetCullMode(R::CullMode::None); gpu.SetBlend(R::BlendState::Off());
      gpu.UseProgram(prog); gpu.SetUniformVec4(gpu.GetUniformLocation(prog, "uCor"), 1.0f, 0.0f, 0.0f, 1.0f);
      auto vermelho = [&](int x, int y) { unsigned char p[4] = {}; gpu.ReadPixels(fb, 0, x, y, 1, 1, R::PixelLayout::RGBA, R::PixelType::UByte, p, 1); return p[0] > 200 && p[1] < 50; };
      auto linhaVermelha = [&](int x, int y0, int y1) { for (int y = y0; y <= y1; ++y) if (vermelho(x, y)) return true; return false; };
      gpu.Clear(R::ClearColor, 0, 0, 0, 1);
      gpu.BindVertexInput(mesh); gpu.DrawIndexed(R::Primitive::Triangles, 3, R::IndexType::UInt32);
      CHECK(vermelho(32, 28));
      // Ler so o canal vermelho (o ES so garante RGBA: le assim e converte)
      unsigned char r1[4] = { 7, 7, 7, 7 };
      gpu.ReadPixels(fb, 0, 32, 28, 2, 1, R::PixelLayout::Red, R::PixelType::UByte, r1, 1);
      CHECK(r1[0] == 255 && r1[1] == 255 && r1[2] == 7);
      gpu.Clear(R::ClearColor, 0, 0, 0, 1);
      gpu.SetWireframe(true);
      gpu.DrawIndexed(R::Primitive::Triangles, 3, R::IndexType::UInt32);
      gpu.SetWireframe(false);
      CHECK(!vermelho(32, 28) && linhaVermelha(32, 1, 5));                                     // miolo vazio, aresta de baixo desenhada
      // Mexeu nos indices: o arame acompanha (triangulo virado, aresta de cima)
      const float tri2[6] = { -0.9f,0.9f,  0.9f,0.9f,  0.0f,-0.9f };
      gpu.UpdateBuffer(vb, 0, sizeof(tri2), tri2);
      const unsigned int idx2[3] = { 2, 1, 0 };
      gpu.UpdateBuffer(ib, 0, sizeof(idx2), idx2);
      gpu.Clear(R::ClearColor, 0, 0, 0, 1);
      gpu.SetWireframe(true);
      gpu.DrawIndexed(R::Primitive::Triangles, 3, R::IndexType::UInt32);
      gpu.SetWireframe(false);
      CHECK(!vermelho(32, 36) && linhaVermelha(32, 58, 62) && !linhaVermelha(8, 1, 5));         // aresta de cima; embaixo so a ponta
      gpu.Clear(R::ClearColor, 0, 0, 0, 1);
      gpu.DrawIndexed(R::Primitive::Triangles, 3, R::IndexType::UInt32);                      // de volta ao cheio
      CHECK(vermelho(32, 36));
      gpu.BindVertexInput({});
      unsigned int erros = 0; for (unsigned int e = gpu.PopError(); e != 0 && erros < 16; e = gpu.PopError()) ++erros;
      CHECK(erros == 0);
      for (R::TextureHandle* h : { &cor, &prof, &hdr, &trgb }) gpu.DestroyTexture(*h);
      for (R::FramebufferHandle* h : { &fb, &fbh, &fbt }) gpu.DestroyFramebuffer(*h);
      for (R::BufferHandle* h : { &vb, &ib }) gpu.DestroyBuffer(*h);
      gpu.DestroyVertexInput(mesh); gpu.DestroyProgram(prog);
      R::DestroyDevice();
    }
    if (window) SDL_DestroyWindow(window);

    // O jogo inteiro (cena com sombras, ceu, pos-processamento) no OpenGL e no OpenGL ES: mesma imagem.
    SDL_setenv_unsafe("VERTEX_FIXED_TIME", "1", 1);
    auto jogar = [](R::Preference graficos, const std::string& foto) {
      EngineConfig config;
      config.scenePath = "Assets/Scenes/visual.vscene";
      config.width = 640; config.height = 360; config.vsync = false; config.audio = false;
      config.exitAfterFrames = 12; config.screenshotPath = foto; config.saveSettingsOnExit = false;
      config.graphics = graficos;
      Engine engine;
      const bool ok = engine.Initialize(config);
      if (ok) engine.Run();
      engine.Shutdown();
      return ok;
    };
    const std::string fotoGL = (fs::temp_directory_path() / "vertex52_gl.png").string();
    const std::string fotoES = (fs::temp_directory_path() / "vertex52_es.png").string();
    fs::remove(fotoGL); fs::remove(fotoES);
    const bool temGL = jogar(R::Preference::OpenGL, fotoGL);
    const bool temES = jogar(R::Preference::OpenGLES, fotoES);
    CHECK(temGL && temES);
    double diferentes = 100.0;
    if (temGL && temES) {
      SDL_Surface* a = IMG_Load(fotoGL.c_str());
      SDL_Surface* b = IMG_Load(fotoES.c_str());
      SDL_Surface* ca = a ? SDL_ConvertSurface(a, SDL_PIXELFORMAT_RGBA32) : nullptr;
      SDL_Surface* cb = b ? SDL_ConvertSurface(b, SDL_PIXELFORMAT_RGBA32) : nullptr;
      CHECK(ca && cb && ca->w == cb->w && ca->h == cb->h);
      if (ca && cb && ca->w == cb->w && ca->h == cb->h) {
        size_t n = 0;
        for (int y = 0; y < ca->h; ++y) {
          const unsigned char* la = static_cast<const unsigned char*>(ca->pixels) + y * ca->pitch;
          const unsigned char* lb = static_cast<const unsigned char*>(cb->pixels) + y * cb->pitch;
          for (int x = 0; x < ca->w * 4; x += 4)
            if (std::abs(la[x] - lb[x]) > 16 || std::abs(la[x + 1] - lb[x + 1]) > 16 || std::abs(la[x + 2] - lb[x + 2]) > 16) ++n;
        }
        diferentes = 100.0 * double(n) / double(size_t(ca->w) * ca->h);
        CHECK(diferentes < 0.5);
      }
      SDL_DestroySurface(ca); SDL_DestroySurface(cb); SDL_DestroySurface(a); SDL_DestroySurface(b);
    }
    std::cout << "52 OpenGL ES 3.0 (escolha, alvo com profundidade e HDR, pixels RGB, ler Red, arame por linhas que acompanha os indices; jogo igual ao OpenGL: "
              << diferentes << "% de pixels diferentes) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  { // 53. Gestos de toque (modo toque do editor): tap, dois toques, segurar, arrastar com folga, 2 dedos (pan e pinca)
    const int before = fails;
    using VertexEditor::TouchGestures;
    TouchGestures g;
    // Toque rapido parado = tap; outro logo depois no mesmo lugar = dois toques.
    g.Down(1, 100, 100, 0.00); g.Up(1, 102, 101, 0.10);
    TouchGestures::Frame f = g.Take();
    CHECK(f.tap && !f.doubleTap && f.x == 102.0f && f.fingers == 0);
    g.Down(1, 105, 100, 0.20); g.Up(1, 105, 100, 0.28);
    f = g.Take();
    CHECK(f.doubleTap && !f.tap);
    CHECK(!g.Take().tap);                                                                   // eventos nao se repetem
    // Toque demorado (sem segurar o bastante) nao e tap; longe no tempo nao e dois toques.
    g.Down(1, 10, 10, 1.0); g.Up(1, 10, 10, 1.4);
    CHECK(!g.Take().tap);
    g.Down(1, 10, 10, 2.0); g.Up(1, 10, 10, 2.1); g.Take();
    g.Down(1, 10, 10, 3.0); g.Up(1, 10, 10, 3.1);
    f = g.Take(); CHECK(f.tap && !f.doubleTap);
    // Segurar parado = longPress (uma vez so), e soltar depois nao vira tap.
    g.Down(1, 50, 60, 10.0); g.Update(10.3); CHECK(!g.Take().longPress);
    g.Update(10.6); f = g.Take(); CHECK(f.longPress && f.x == 50.0f && f.y == 60.0f && f.held && f.fingers == 1);
    g.Update(11.0); CHECK(!g.Take().longPress);
    g.Up(1, 50, 60, 11.1); CHECK(!g.Take().tap);
    // Arrastar: a folga (10) nao conta; depois anda junto com o dedo.
    g.Down(1, 0, 0, 20.0); g.Move(1, 6, 0); f = g.Take();
    CHECK(!f.moved && f.dragX == 0.0f);
    g.Move(1, 15, 0); f = g.Take(); CHECK(f.moved && f.dragX == 0.0f);                   // passou da folga: comeca daqui
    g.Move(1, 25, 4); g.Move(1, 40, 4); f = g.Take(); CHECK(f.dragX == 25.0f && f.dragY == 4.0f);
    g.Update(25.0); CHECK(!g.Take().longPress);                                             // andou: nao vira segurar
    g.Up(1, 40, 4, 25.1); CHECK(!g.Take().tap);
    // 2 dedos: o meio anda (pan) e a distancia muda (pinca); nao vira giro nem tap.
    g.Down(1, 100, 100, 30.0); g.Down(2, 200, 100, 30.05);
    f = g.Take(); CHECK(f.multi && f.fingers == 2);
    g.Move(1, 80, 110); g.Move(2, 220, 110);
    f = g.Take(); CHECK(f.panY == 10.0f && std::fabs(f.panX) < 0.01f && f.pinch > 30.0f && f.dragX == 0.0f);
    g.Move(1, 90, 110); g.Move(2, 210, 110);
    f = g.Take(); CHECK(f.pinch < -15.0f);                                                  // fechando
    g.Up(2, 210, 110, 30.5);
    g.Move(1, 140, 110); f = g.Take(); CHECK(f.dragX == 0.0f && f.multi && f.fingers == 1);   // sobrou 1 dedo: nao gira
    g.Up(1, 140, 110, 30.6); f = g.Take(); CHECK(!f.tap && f.fingers == 0);
    // Cancelar (o sistema tirou o toque) zera tudo; dedo desconhecido e ignorado.
    g.Down(1, 0, 0, 40.0); g.Cancel(); CHECK(!g.Active() && g.Take().fingers == 0);
    g.Move(9, 1, 1); g.Up(9, 1, 1, 41.0); CHECK(!g.Take().tap);
    std::cout << "53 gestos de toque (tap, dois toques, segurar, folga do arrastar, 2 dedos: pan e pinca, cancelar) " << (fails == before ? "ok" : "COM FALHA") << "\n";
  }
  std::cout << (fails ? "TESTES COM FALHA\n" : "todos os testes passaram\n");
  return fails;
}
