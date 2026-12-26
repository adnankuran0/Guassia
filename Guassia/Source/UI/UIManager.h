#pragma once
#include <functional>
#include <memory>
#include <type_traits>
#include <vector>
#include "UI/DockspaceLayout.h"
#include "UI/IPanel.h"

namespace gs::ui {

class UIManager
{
public:
    template <typename T, typename... Args>
    T* RegisterPanel(Args&&... args)
    {
        static_assert(std::is_base_of_v<IPanel, T>, "T must derive from gs::ui::IPanel");
        auto panel = std::make_unique<T>(std::forward<Args>(args)...);
        T* rawPtr = panel.get();
        m_Panels.push_back(std::move(panel));
        return rawPtr;
    }

    void SetFileCallbacks(FileMenuCallbacks callbacks) { m_FileCallbacks = std::move(callbacks); }
    void SetEditCallbacks(EditMenuCallbacks callbacks) { m_EditCallbacks = std::move(callbacks); }
    void RequestResetLayout() { m_Layout.RequestResetLayout(); }
    void RequestUnsavedChangesModal(
        std::string promptText,
        std::function<void()> onSave,
        std::function<void()> onDontSave,
        std::function<void()> onCancel = nullptr)
    {
        m_Layout.RequestUnsavedChangesModal(
            std::move(promptText),
            std::move(onSave),
            std::move(onDontSave),
            std::move(onCancel));
    }

    void OnUpdate(float dt);
    void Render(const StatusBarInfo& statusInfo);

private:
    std::vector<std::unique_ptr<IPanel>> m_Panels;
    DockspaceLayout m_Layout;
    FileMenuCallbacks m_FileCallbacks;
    EditMenuCallbacks m_EditCallbacks;
};

}
