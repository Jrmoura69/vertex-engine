#include "UndoStack.h"

#include <algorithm>

namespace VertexEditor
{
    namespace
    {
        const std::string EmptyLabel;
    }

    UndoStack::UndoStack(size_t steps)
        : maxSteps(std::max<size_t>(steps, 1))
    {
    }

    void UndoStack::Push(const State& before)
    {
        undoStates.push_back(before);
        redoStates.clear();

        while (undoStates.size() > maxSteps)
        {
            undoStates.pop_front();
        }
    }

    bool UndoStack::CanUndo() const
    {
        return !undoStates.empty();
    }

    bool UndoStack::CanRedo() const
    {
        return !redoStates.empty();
    }

    UndoStack::State UndoStack::Undo(const State& current)
    {
        if (undoStates.empty())
        {
            return current;
        }

        State previous = undoStates.back();
        undoStates.pop_back();

        // O estado atual leva o nome da acao desfeita, para o "Refazer X".
        State redo = current;
        redo.label = previous.label;
        redoStates.push_back(redo);

        return previous;
    }

    UndoStack::State UndoStack::Redo(const State& current)
    {
        if (redoStates.empty())
        {
            return current;
        }

        State next = redoStates.back();
        redoStates.pop_back();

        State undo = current;
        undo.label = next.label;
        undoStates.push_back(undo);

        return next;
    }

    const std::string& UndoStack::GetUndoLabel() const
    {
        return undoStates.empty() ? EmptyLabel : undoStates.back().label;
    }

    const std::string& UndoStack::GetRedoLabel() const
    {
        return redoStates.empty() ? EmptyLabel : redoStates.back().label;
    }

    size_t UndoStack::GetUndoCount() const
    {
        return undoStates.size();
    }

    size_t UndoStack::GetRedoCount() const
    {
        return redoStates.size();
    }

    void UndoStack::Clear()
    {
        undoStates.clear();
        redoStates.clear();
    }
}
