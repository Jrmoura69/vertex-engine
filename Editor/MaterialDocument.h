#pragma once

#include <string>
#include <vector>

namespace Vertex
{
    class Material;
    class Scene;
    class AssetProvider;
}

namespace VertexEditor
{
    /*
        Um material (.vmat) aberto no Editor de Material.

        O documento nao desenha nada (nao usa ImGui): guarda o caminho,
        o texto salvo (para saber se ha mudancas) e o desfazer proprio
        do material. Os valores ficam num Material "de trabalho" que o
        editor mostra na pre-visualizacao e copia para os objetos da
        cena ligados ao arquivo.

            doc.Open("Assets/Materials/M_Pedra.vmat", texto, trabalho, assets);
            doc.BeginEdit(trabalho, "Cor");   // antes de mexer
            trabalho.SetBaseColor(...);
            doc.CommitEdit(trabalho);          // entra no desfazer se mudou
            if (doc.IsDirty(trabalho)) ...     // falta salvar
            texto = doc.Serialize(trabalho);   // grava no arquivo
            doc.MarkSaved(trabalho);
    */
    class MaterialDocument
    {
    public:
        static constexpr size_t MaxUndo = 100;

        bool Open(const std::string& path, const std::string& text, Vertex::Material& working, Vertex::AssetProvider& assets);
        void Close();

        bool IsOpen() const { return !path.empty(); }
        const std::string& Path() const { return path; }
        std::string Name() const;   // nome do arquivo sem a pasta e sem .vmat

        // Texto do arquivo (formato vertex-material).
        static std::string Serialize(const Vertex::Material& working);

        bool IsDirty(const Vertex::Material& working) const;
        void MarkSaved(const Vertex::Material& working);
        const std::string& SavedText() const { return savedText; }

        // Desfazer
        void BeginEdit(const Vertex::Material& working, const std::string& label);
        bool CommitEdit(const Vertex::Material& working);   // true se mudou algo
        void CancelEdit() { pending = false; }
        bool IsEditing() const { return pending; }

        bool CanUndo() const { return !undoStack.empty(); }
        bool CanRedo() const { return !redoStack.empty(); }
        const std::string& UndoLabel() const;
        const std::string& RedoLabel() const;
        bool Undo(Vertex::Material& working, Vertex::AssetProvider& assets);
        bool Redo(Vertex::Material& working, Vertex::AssetProvider& assets);

        // Descarta o que nao foi salvo (volta ao texto do arquivo).
        bool Revert(Vertex::Material& working, Vertex::AssetProvider& assets);

        // Arquivo renomeado/movido no navegador: so troca o caminho.
        void SetPath(const std::string& newPath) { path = newPath; }

    private:
        struct Entry
        {
            std::string label;
            std::string text;
        };

        bool Restore(const std::string& text, Vertex::Material& working, Vertex::AssetProvider& assets);

        std::string path;
        std::string savedText;

        std::vector<Entry> undoStack;
        std::vector<Entry> redoStack;

        bool pending = false;
        Entry pendingEntry;
    };

    // Objetos da cena ligados a um .vmat (Material::GetAssetSource).
    int CountMaterialUsers(const Vertex::Scene& scene, const std::string& path);

    // Copia o material para todos os objetos ligados ao arquivo. Cada um
    // mantem o proprio shader e continua ligado. Devolve quantos mudaram.
    int SyncMaterialUsers(Vertex::Scene& scene, const std::string& path, const Vertex::Material& source);

    // Arquivo renomeado/movido: os objetos passam a apontar para o novo caminho.
    int RelinkMaterialUsers(Vertex::Scene& scene, const std::string& oldPath, const std::string& newPath);
}
