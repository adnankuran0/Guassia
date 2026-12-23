#pragma once
#include <string_view>
#include "glm/glm.hpp"
#include "imgui.h"
#include "Editor/SplatState.h"

namespace gs::editor {

class SplatEditor;

struct ViewportInput
{
    glm::vec2 mousePos = glm::vec2(0.0f);     // Viewport pixel coordinates (top-left origin)
    glm::vec2 imageMin = glm::vec2(0.0f);     // ImGui screen-space top-left of viewport image
    glm::vec2 viewportSize = glm::vec2(1.0f); // Viewport image size in pixels
    glm::mat4 model = glm::mat4(1.0f);
    glm::mat4 modelView = glm::mat4(1.0f);
    glm::mat4 proj = glm::mat4(1.0f);
    bool isHovered = false;
    bool leftDown = false;
    bool leftClicked = false;
    bool leftReleased = false;
    bool shiftDown = false;
    bool ctrlDown = false;
    float scrollDelta = 0.0f;

    SelectionMode GetSelectionMode() const
    {
        if (ctrlDown)
            return SelectionMode::Subtract;
        if (shiftDown)
            return SelectionMode::Add;
        return SelectionMode::Replace;
    }
};

class IEditorTool
{
public:
    virtual ~IEditorTool() = default;

    virtual std::string_view GetId() const = 0;
    virtual std::string_view GetName() const = 0;
    virtual std::string_view GetShortcutHint() const = 0;

    virtual void OnActivate() {}
    virtual void OnDeactivate() {}
    virtual void OnCancel() {}
    virtual bool ClearsSelectionOnCancel() const { return true; }

    virtual void OnInput(const ViewportInput& input, SplatEditor& editor) = 0;
    virtual void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const = 0;
    virtual void OnRenderInspector() {}
};

} // namespace gs::editor
