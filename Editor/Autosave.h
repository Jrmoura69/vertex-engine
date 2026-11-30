#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace VertexEditor
{
    /*
        Salvamento automatico e recuperacao depois de uma queda.

        - Enquanto o projeto esta aberto existe <projeto>/.vertex/session.lock
          (com o numero do processo). Fechar direito apaga o arquivo.
        - A cada N minutos, se a cena tem alteracoes, uma copia vai para
          <projeto>/.vertex/autosave/ (a cena de verdade nao e tocada).
          A copia e gravada num .tmp e renomeada: uma queda no meio da
          gravacao nao estraga a copia anterior.
        - Ao abrir o projeto: copias mais novas que a cena salva sao
          oferecidas para recuperar. Se o session.lock e de um editor que
          ainda esta rodando, o projeto esta aberto em outro editor: nada e
          oferecido nem apagado.

        Sem ImGui: a janela de recuperacao fica no EditorApp. No celular
        (versao futura) o sistema pode fechar o app sem aviso; o editor
        salva tambem quando o app vai para segundo plano.
    */
    struct RecoveryEntry
    {
        std::string autosaveFile;   // absoluto
        std::string scene;          // relativo ao projeto ("" = cena nova, nunca salva)
        std::int64_t savedAt = 0;   // segundos desde 1970
        std::string engine;         // versao da engine que gravou
    };

    class Autosave
    {
    public:
        static std::string Folder(const std::string& projectRoot);
        static std::string LockPath(const std::string& projectRoot);

        // Comeca a sessao: grava o session.lock. Devolve false (e nao
        // grava) se outro editor vivo esta com o projeto aberto.
        bool BeginSession(const std::string& projectRoot);

        // Fecha a sessao: apaga o session.lock e, com discard, as copias.
        void EndSession(bool discard = true);

        bool InSession() const { return !root.empty(); }
        bool OtherEditorRunning() const { return otherEditor; }

        // Grava a copia de uma cena (relativa ao projeto, "" = cena nova).
        bool Write(const std::string& sceneRelative, const std::string& sceneText);

        // Apaga a copia de uma cena (ao salvar de verdade ou descartar).
        void Remove(const std::string& sceneRelative);
        void RemoveAll();

        // Conta o tempo; true quando chegou a hora (intervalo em minutos, 0 = desligado).
        bool Tick(float seconds, float intervalMinutes);
        void ResetTimer() { timer = 0.0f; }

        std::int64_t LastSave() const { return lastSave; }

        // Copias que valem recuperar: mais novas que a cena salva (ou de
        // uma cena que nunca foi salva). Copias velhas sao apagadas.
        static std::vector<RecoveryEntry> FindRecoverable(const std::string& projectRoot);

        // Nome do arquivo da copia de uma cena ("Scenes/main.vscene" -> "Scenes_main.vscene").
        static std::string FileNameFor(const std::string& sceneRelative);

        // "30/11 14:03"
        static std::string FormatTime(std::int64_t seconds);

        // O processo ainda roda? (para saber se o session.lock e de uma queda)
        static bool ProcessAlive(std::int64_t pid);
        static std::int64_t CurrentProcess();

    private:
        std::string root;
        float timer = 0.0f;
        std::int64_t lastSave = 0;
        bool otherEditor = false;
    };
}
