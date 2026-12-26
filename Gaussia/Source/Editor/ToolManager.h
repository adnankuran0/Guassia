#pragma once
#include <cstddef>
#include <memory>
#include <type_traits>
#include <vector>
#include "Editor/IEditorTool.h"

namespace gs::editor {

class ToolManager
{
public:
    template <typename T, typename... Args>
    T* RegisterTool(Args&&... args)
    {
        static_assert(std::is_base_of_v<IEditorTool, T>, "T must derive from gs::editor::IEditorTool");
        auto tool = std::make_unique<T>(std::forward<Args>(args)...);
        T* rawPtr = tool.get();
        m_Tools.push_back(std::move(tool));
        if (m_Tools.size() == 1)
            m_Tools[0]->OnActivate();
        return rawPtr;
    }

    size_t GetToolCount() const { return m_Tools.size(); }
    size_t GetActiveIndex() const { return m_ActiveIndex; }
    IEditorTool* GetTool(size_t index) const;
    IEditorTool* GetActiveTool() const;
    void SetActiveTool(size_t index);

    void HandleGlobalShortcuts(bool viewportActive, SplatEditor& editor);
    void HandleViewportInput(const ViewportInput& input, SplatEditor& editor);
    void DrawActiveOverlay(ImDrawList* drawList, const ViewportInput& input) const;
    void RenderActiveToolInspector();

private:
    std::vector<std::unique_ptr<IEditorTool>> m_Tools;
    size_t m_ActiveIndex = 0;
};

} // namespace gs::editor
