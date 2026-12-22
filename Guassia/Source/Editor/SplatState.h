#pragma once
#include <cstdint>
#include <vector>
#include "glm/glm.hpp"

namespace gs::editor {

enum SplatStateFlags : uint32_t
{
    StateNone     = 0u,
    StateSelected = 1u << 0,
    StateDeleted  = 1u << 1,
    StateHidden   = 1u << 2,
};

enum class SelectionMode : uint32_t
{
    Replace  = 0u,
    Add      = 1u,
    Subtract = 2u,
};

enum class EditOp : uint32_t
{
    BoxSelect       = 0u,
    BrushSelect     = 1u,
    LassoSelect     = 2u,
    SelectAll       = 3u,
    InvertSelection = 4u,
    ClearSelection  = 5u,
    DeleteSelected  = 6u,
};

struct EditCommand
{
    EditOp op = EditOp::BoxSelect;
    SelectionMode mode = SelectionMode::Replace;
    glm::vec4 shapeParams = glm::vec4(0.0f);
    std::vector<glm::vec2> lassoPoints;
};

} // namespace gs::editor
