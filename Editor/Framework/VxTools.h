#pragma once

// Ferramentas do Vertex Editor (modulos): editor de terreno, de folhagem...
// Cada ferramenta e uma classe que pode ter o seu painel, os seus comandos
// (com atalhos que o usuario troca), itens no menu Ferramentas e mexer no
// viewport (desenhar por cima e receber o mouse). Para criar uma nova:
//
//   class MinhaFerramenta : public VxTool { ... };
//   tools.Register(std::make_unique<MinhaFerramenta>(...));
//
// Nada aqui depende do Dear ImGui; o desenho fica a cargo da ferramenta.

#include "VxCommands.h"

#include <memory>
#include <string>
#include <vector>

namespace VertexEditor
{
    // O que o viewport passa para a ferramenta ativa a cada frame.
    struct VxViewportContext
    {
        float x = 0, y = 0, width = 0, height = 0;   // area da cena na tela
        float mouseX = 0, mouseY = 0;
        bool hovered = false;                         // mouse em cima da cena
        float deltaTime = 0;
    };

    class VxTool
    {
    public:
        virtual ~VxTool() = default;

        virtual const char* Id() const = 0;          // "terrain"
        virtual const char* Name() const = 0;        // "Editor de Terreno"
        virtual int Icon() const { return 0; }       // Theme::Icon
        virtual const char* Description() const { return ""; }

        // Pode ligar agora? (ex.: o terreno precisa de um terreno selecionado)
        virtual bool CanActivate() const { return true; }
        virtual void OnActivate() {}
        virtual void OnDeactivate() {}

        // Painel proprio (janela com o nome da ferramenta, so com ela ativa).
        virtual bool HasPanel() const { return false; }
        virtual void DrawPanel() {}

        // Viewport: true = a ferramenta usou o mouse (a cena nao seleciona nada).
        virtual bool HandleViewport(const VxViewportContext&) { return false; }
        virtual void DrawViewportOverlay(const VxViewportContext&) {}

        // Comandos da ferramenta (atalhos so valem com ela ativa).
        virtual void RegisterCommands(VxCommandRegistry&) {}

        // Itens extras no menu Ferramentas (abaixo do nome).
        virtual void DrawMenuItems() {}

        // Chamado todo frame com a ferramenta ativa (pode se desligar sozinha).
        virtual bool StillValid() const { return true; }
    };

    class VxToolRegistry
    {
    public:
        // Guarda a ferramenta (o id precisa ser unico) e registra os comandos.
        VxTool* Register(std::unique_ptr<VxTool> tool, VxCommandRegistry* commands = nullptr);

        VxTool* Find(const std::string& id) const;
        const std::vector<std::unique_ptr<VxTool>>& All() const { return tools; }

        // Liga uma ferramenta (desliga a anterior). false se nao pode.
        bool Activate(const std::string& id);
        void Deactivate();
        VxTool* Active() const { return active; }
        bool IsActive(const std::string& id) const { return active && id == active->Id(); }

        // Desliga a ativa se ela deixou de valer (objeto apagado, Play...).
        void Validate();

    private:
        std::vector<std::unique_ptr<VxTool>> tools;
        VxTool* active = nullptr;
    };
}
