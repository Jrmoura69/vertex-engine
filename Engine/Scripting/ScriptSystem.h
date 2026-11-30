#pragma once

#include "../Scenes/GameObject.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Vertex
{
    class Scene;
    class Input;
    class AudioSystem;
    class UIRenderer;
    class Font;
    class AssetCache;

    /*
        O que os scripts podem usar do programa que os roda (o jogo ou o
        editor no Play). Tudo opcional: sem 'input', as teclas valem
        "nao apertada"; sem 'ui', UI.Text nao desenha nada; etc.
    */
    struct ScriptServices
    {
        Input* input = nullptr;
        AudioSystem* audio = nullptr;
        UIRenderer* ui = nullptr;
        const Font* font = nullptr;          // fonte do UI.Text (qualquer tamanho; e escalada)
        AssetCache* assets = nullptr;        // para Scene.Spawn (prefabs e modelos)

        // Tamanho da area do jogo em pixels e o mouse dentro dela.
        std::function<void(float& width, float& height)> viewSize;
        std::function<void(float& x, float& y)> mousePosition;

        std::function<void(const std::string& path)> loadScene;  // Scene.Load (troca no proximo frame)
        std::function<void()> quit;                              // Game.Quit

        // Pasta dos saves (Save.Write). Sem isto (ou vazia) = "Saves" na pasta atual.
        std::function<std::string()> saveFolder;

        // Tela cheia (tela de opcoes). Sem isto, Game.SetFullscreen nao faz nada.
        std::function<void(bool fullscreen)> setFullscreen;
        std::function<bool()> isFullscreen;

        // Mensagem de erro de script (padrao: std::cerr, que o console do editor mostra em vermelho).
        std::function<void(const std::string& message)> onError;
    };

    // Uma variavel declarada em 'props' no script (editavel no inspetor).
    struct ScriptProperty
    {
        std::string name;
        PropertyValue value;
    };

    /*
        Scripts Lua da Vertex (o equivalente aos scripts C# da Unity).

        Cada objeto pode ter UM arquivo .lua (GameObject::SetScript). O
        arquivo devolve uma tabela com as funcoes do objeto:

            local Moeda = { props = { giro = 90 } }

            function Moeda:Start() end
            function Moeda:Update(dt)
                self.object:Rotate(Vec3(0, self.giro * dt, 0))
            end
            function Moeda:OnCollisionEnter(outro) end
            function Moeda:OnCollisionExit(outro) end

            return Moeda

        Uso pelo jogo / editor:
            scripts.Initialize(scene, servicos);
            scripts.Start();        // depois de abrir a cena (ou no Play)
            scripts.Update(dt);     // todo frame, ANTES de scene.Update(dt)
            scripts.Stop();         // antes de trocar ou recarregar a cena

        Erros de script nao derrubam nada: a mensagem (com arquivo e linha)
        vai para o console, e a funcao que falhou fica desligada naquele
        objeto ate o arquivo ser salvo de novo (recarga automatica).

        Manual da API em Lua: docs/ScriptsLua.md
    */
    class ScriptSystem
    {
    public:
        ScriptSystem();
        ~ScriptSystem();

        ScriptSystem(const ScriptSystem&) = delete;
        ScriptSystem& operator=(const ScriptSystem&) = delete;

        bool Initialize(Scene& scene, const ScriptServices& services);
        void Shutdown();
        bool IsInitialized() const;

        // Cria uma instancia para cada objeto com script e chama Start.
        void Start();

        // Para tudo (as instancias somem; a cena nao e mexida).
        void Stop();

        // Objetos novos ganham instancia, Update(dt) de todos, e
        // arquivos .lua alterados sao recarregados (a cada meio segundo).
        void Update(float deltaTime);

        bool IsRunning() const;

        // Ha algum objeto com script rodando? (o jogo padrao desliga a
        // camera livre de teste quando os scripts estao no comando)
        bool HasRunningScripts() const;

        // Recarrega os .lua que mudaram no disco. Devolve quantos.
        // As instancias continuam com os valores atuais (so o codigo muda).
        int ReloadChangedScripts();

        // Variaveis de 'props' do script, em ordem alfabetica.
        bool GetScriptProperties(const std::string& path, std::vector<ScriptProperty>& out, std::string& error);

        // Zera o save atual (Save.Set/Get) e Game.data: um jogo novo.
        // O editor chama ao apertar Play (um Play nao herda o anterior);
        // trocar de cena NAO zera (o inventario e os pontos continuam).
        void ResetGameData();

        // Descricao de uma mecanica (nome, eventos, acoes, parametros em
        // ordem) lida do script. false = nao e mecanica ou tem erro.
        bool GetMechanicInfo(const std::string& path, MechanicInfo& out, std::string& error);

        // Quantos erros de script ja aconteceram.
        int GetErrorCount() const;

        // Velocidade do tempo do jogo (Time.SetScale / Game.SetPaused).
        // Quem roda a cena multiplica o dt por isto: 0 = pausado.
        float GetTimeScale() const;
        void SetTimeScale(float scale);

        // Perfilador: memoria do Lua (KB) e quantos objetos tem script rodando.
        float GetLuaMemoryKB() const;
        int GetInstanceCount() const;

        // Roda um trecho de Lua no mesmo ambiente dos scripts (testes).
        bool RunString(const std::string& code, const std::string& chunkName, std::string& error);

        // Arquivo .lua novo, ja com Start/Update/OnCollisionEnter comentados.
        static bool WriteTemplate(const std::string& path, const std::string& className);

        struct Impl; // detalhes (Lua/sol2) ficam so no .cpp

    private:
        std::unique_ptr<Impl> impl;
    };
}
