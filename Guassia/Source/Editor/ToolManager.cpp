#include "Editor/ToolManager.h"
#include "Editor/SplatEditor.h"

namespace gs::editor {

IEditorTool* ToolManager::GetTool(size_t index) const
{
    if (index >= m_Tools.size())
        return nullptr;
    return m_Tools[index].get();
}

IEditorTool* ToolManager::GetActiveTool() const
{
    return GetTool(m_ActiveIndex);
}

void ToolManager::SetActiveTool(size_t index)
{
    if (index >= m_Tools.size() || index == m_ActiveIndex)
        return;

    if (auto* prev = GetActiveTool())
        prev->OnDeactivate();
    m_ActiveIndex = index;
    if (auto* next = GetActiveTool())
        next->OnActivate();
}

void ToolManager::HandleGlobalShortcuts(bool viewportActive, SplatEditor& editor)
{
    if (!viewportActive || ImGui::GetIO().WantTextInput)
        return;

    ImGuiIO& io = ImGui::GetIO();
    const bool ctrl = io.KeyCtrl;

    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_A, false))
        editor.QueueSelectAll();
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_I, false))
        editor.QueueInvertSelection();
    else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        auto* tool = GetActiveTool();
        if (tool)
            tool->OnCancel();
        if (!tool || tool->ClearsSelectionOnCancel())
            editor.QueueClearSelection();
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false))
    {
        editor.QueueDeleteSelected();
    }
    else if (!ctrl)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_1, false) || ImGui::IsKeyPressed(ImGuiKey_B, false))
            SetActiveTool(0);
        else if (ImGui::IsKeyPressed(ImGuiKey_2, false) || ImGui::IsKeyPressed(ImGuiKey_R, false))
            SetActiveTool(1);
        else if (ImGui::IsKeyPressed(ImGuiKey_3, false) || ImGui::IsKeyPressed(ImGuiKey_L, false))
            SetActiveTool(2);
        else if (ImGui::IsKeyPressed(ImGuiKey_4, false) || ImGui::IsKeyPressed(ImGuiKey_M, false))
            SetActiveTool(3);
        else if (ImGui::IsKeyPressed(ImGuiKey_5, false) || ImGui::IsKeyPressed(ImGuiKey_F, false))
            SetActiveTool(4);
        else if (ImGui::IsKeyPressed(ImGuiKey_6, false) || ImGui::IsKeyPressed(ImGuiKey_T, false))
            SetActiveTool(5);
    }
}

void ToolManager::HandleViewportInput(const ViewportInput& input, SplatEditor& editor)
{
    if (auto* tool = GetActiveTool())
        tool->OnInput(input, editor);
}

void ToolManager::DrawActiveOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    if (auto* tool = GetActiveTool())
        tool->OnDrawOverlay(drawList, input);
}

void ToolManager::RenderActiveToolInspector()
{
    if (auto* tool = GetActiveTool())
        tool->OnRenderInspector();
}

} // namespace gs::editor
