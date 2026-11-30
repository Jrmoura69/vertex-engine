#include "VxTools.h"

namespace VertexEditor
{
    VxTool* VxToolRegistry::Register(std::unique_ptr<VxTool> tool, VxCommandRegistry* commands)
    {
        if (!tool || Find(tool->Id()))
        {
            return nullptr;
        }

        if (commands)
        {
            tool->RegisterCommands(*commands);
        }

        tools.push_back(std::move(tool));
        return tools.back().get();
    }

    VxTool* VxToolRegistry::Find(const std::string& id) const
    {
        for (const auto& tool : tools)
        {
            if (id == tool->Id()) return tool.get();
        }

        return nullptr;
    }

    bool VxToolRegistry::Activate(const std::string& id)
    {
        VxTool* tool = Find(id);

        if (!tool || !tool->CanActivate())
        {
            return false;
        }

        if (active == tool)
        {
            return true;
        }

        Deactivate();
        active = tool;
        active->OnActivate();
        return true;
    }

    void VxToolRegistry::Deactivate()
    {
        if (active)
        {
            VxTool* old = active;
            active = nullptr;
            old->OnDeactivate();
        }
    }

    void VxToolRegistry::Validate()
    {
        if (active && !active->StillValid())
        {
            Deactivate();
        }
    }
}
