#pragma once

#include <cstddef>
#include <deque>
#include <string>

namespace VertexEditor
{
    /*
        Desfazer / refazer por "fotografias" da cena.

        Antes de cada acao o editor guarda a cena inteira como texto
        (o mesmo JSON do arquivo .vscene). Desfazer = voltar para a
        fotografia anterior. Simples e vale para QUALQUER acao (mover,
        apagar, trocar material...), sem codigo especial para cada uma.

            undo.Push(estadoAntes, "Mover Cubo");     // antes de mudar
            ...
            if (undo.CanUndo()) estado = undo.Undo(estadoAtual);
            if (undo.CanRedo()) estado = undo.Redo(estadoAtual);
    */
    class UndoStack
    {
    public:
        struct State
        {
            std::string scene;     // JSON da cena
            int selection = -1;    // posicao do objeto selecionado na lista (-1 = nenhum)
            std::string label;     // nome da acao ("Mover Cubo")
        };

        explicit UndoStack(size_t maxSteps = 100);

        // Guarda o estado de ANTES de uma acao. Apaga o "refazer".
        void Push(const State& before);

        bool CanUndo() const;
        bool CanRedo() const;

        // Recebe o estado atual (vai para o refazer) e devolve o anterior.
        State Undo(const State& current);
        State Redo(const State& current);

        // Nome da proxima acao a desfazer/refazer ("" se nao houver).
        const std::string& GetUndoLabel() const;
        const std::string& GetRedoLabel() const;

        size_t GetUndoCount() const;
        size_t GetRedoCount() const;

        void Clear();

    private:
        std::deque<State> undoStates;
        std::deque<State> redoStates;
        size_t maxSteps;
    };
}
