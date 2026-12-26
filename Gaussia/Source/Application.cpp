#include "Application.h"
#include "Logger.h"
#include "Screenshot.h"
#include "Utils.h"
#include "Editor/FocusTool.h"
#include "Editor/SelectionTools.h"
#include "Editor/TransformTool.h"
#include "UI/UITheme.h"
#include "glm/gtc/matrix_transform.hpp"
#include "nvrhi/utils.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <sstream>

namespace gs {

namespace {
std::string ToLowerExt(const std::string& path)
{
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}
} // namespace

bool Application::IsProjectPath(const std::string& path)
{
    const std::string ext = ToLowerExt(path);
    return ext == ".gaussia" || ext == ".guassia";
}

bool Application::IsPlyPath(const std::string& path)
{
    return ToLowerExt(path) == ".ply";
}

Application::Application(std::string initialPath)
    : m_InitialPath(std::move(initialPath))
{
    m_Config = AppConfig::Load();

    m_Window = std::make_unique<Window>(
        static_cast<unsigned int>(m_Config.windowWidth),
        static_cast<unsigned int>(m_Config.windowHeight),
        "Gaussia");
    if (!m_Window->GetHandle())
        throw std::runtime_error("Failed to create application window.");

    if (m_Config.windowMaximized)
        m_Window->Maximize();

    m_Context = std::make_unique<GraphicsContext>(*m_Window);
    m_Swapchain = std::make_unique<Swapchain>(*m_Context, *m_Window);
    m_Renderer = std::make_unique<Renderer>(*m_Context, *m_Swapchain);
    m_ImGuiRenderer = std::make_unique<ImGuiRenderer>(*m_Context, *m_Window);
    ui::ApplyTheme(m_Config.theme == ThemeMode::Light);

    m_CameraController = std::make_unique<CameraController>(m_Camera, *m_Window);
    m_CameraController->SetSpeed(m_Config.cameraSpeed);
    m_CameraController->SetSensitivity(m_Config.cameraSensitivity);

    m_FPSController = std::make_unique<physics::FPSController>(m_Camera, *m_Window, m_VoxelGrid);

    const std::filesystem::path shaderDir = utils::GetExecutableDir() / "Shaders";
    m_SplatEditor.Initialize(m_Context->GetNVRHIDevice(), shaderDir);

    m_ToolManager.RegisterTool<editor::SelectBoxTool>();
    m_ToolManager.RegisterTool<editor::SelectBrushTool>();
    m_ToolManager.RegisterTool<editor::SelectLassoTool>();
    m_MeasureTool = m_ToolManager.RegisterTool<editor::MeasureTool>();
    m_ToolManager.RegisterTool<editor::FocusTool>(*m_CameraController);
    m_ToolManager.RegisterTool<editor::TransformTool>(m_RenderSettings, [this]() { CenterModelToOrigin(); });
    m_SavedMeasureRevision = m_MeasureTool->GetRevision();

    auto initExtent = m_Swapchain->GetExtent();
    CreateViewportTargets(initExtent.width, initExtent.height);

    m_SceneManager.Initialize(
        *m_Context,
        shaderDir,
        m_HdrFramebuffer->getFramebufferInfo(),
        m_DepthOnlyFramebuffer->getFramebufferInfo(),
        m_ViewportFramebuffer->getFramebufferInfo());

    // Recreate blit binding set now that SceneManager created the sampler & layout
    nvrhi::BindingSetDesc blitSetDesc;
    blitSetDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(0, m_HdrColor));
    blitSetDesc.addItem(nvrhi::BindingSetItem::Sampler(1, m_SceneManager.GetBlitSampler()));
    m_BlitBindingSet = m_Context->GetNVRHIDevice()->createBindingSet(blitSetDesc, m_SceneManager.GetBlitBindingLayout());
    m_SplatEditor.SetDepthTexture(m_ViewportDepth.Get(), m_SceneManager.GetBlitSampler());

    m_RenderSettings.shDegree = 0;
    m_RenderSettings.maxShDegree = 0;

    SetupUI();

    m_Window->SetCloseCallback([this]() {
        if (m_ForceClose)
            return;
        if (HasUnsavedChanges())
        {
            glfwSetWindowShouldClose(m_Window->GetHandle(), GLFW_FALSE);
            RequestExit();
        }
    });

    m_Window->SetDropCallback([this](const std::vector<std::string>& paths) {
        if (m_SceneManager.IsBusy())
            return;
        for (const auto& p : paths)
        {
            if (IsPlyPath(p) || IsProjectPath(p))
            {
                RequestWithUnsavedGuard(
                    "You have unsaved changes. Save project before opening the dropped file?",
                    [this, p]() { OpenPathWithVramCheck(p); });
                break;
            }
        }
    });

    if (!m_InitialPath.empty())
        OpenPathWithVramCheck(m_InitialPath);
}

Application::~Application()
{
    SaveConfigState();
    m_SceneManager.CancelAllJobs();
    if (m_Context && m_Context->GetDevice())
        m_Context->GetDevice().waitIdle();

    if (m_ImGuiRenderer)
        m_ImGuiRenderer->ClearTextureCache();

    m_SplatEditor.Shutdown();
    m_SceneManager.Shutdown();

    m_BlitBindingSet = nullptr;
    m_ViewportFramebuffer = nullptr;
    m_DepthOnlyFramebuffer = nullptr;
    m_HdrFramebuffer = nullptr;
    m_ViewportColor = nullptr;
    m_ViewportDepth = nullptr;
    m_HdrColor = nullptr;

    m_ImGuiRenderer.reset();
    m_Renderer.reset();
    m_Swapchain.reset();
    m_Context.reset();
    m_Window.reset();
}

void Application::SaveConfigState()
{
    if (m_Window && m_Window->GetHandle())
    {
        m_Config.windowMaximized = m_Window->IsMaximized();
        if (!m_Config.windowMaximized)
        {
            int w = m_Config.windowWidth;
            int h = m_Config.windowHeight;
            m_Window->GetWindowSize(&w, &h);
            if (w >= 640 && h >= 480)
            {
                m_Config.windowWidth = w;
                m_Config.windowHeight = h;
            }
        }
    }
    if (m_CameraController)
    {
        m_Config.cameraSpeed = m_CameraController->GetSpeed();
        m_Config.cameraSensitivity = m_CameraController->GetSensitivity();
    }
    m_Config.Save();
}

void Application::CreateViewportTargets(uint32_t w, uint32_t h)
{
    w = std::max<uint32_t>(1, w);
    h = std::max<uint32_t>(1, h);

    if (m_VpWidth != 0)
    {
        m_Context->GetDevice().waitIdle();
        m_ImGuiRenderer->InvalidateTexture(m_ViewportColor.Get());
    }

    m_VpWidth = w;
    m_VpHeight = h;

    auto nvrhiDevice = m_Context->GetNVRHIDevice();

    nvrhi::TextureDesc hdrDesc;
    hdrDesc.width = w;
    hdrDesc.height = h;
    hdrDesc.format = nvrhi::Format::RGBA16_FLOAT;
    hdrDesc.isRenderTarget = true;
    hdrDesc.initialState = nvrhi::ResourceStates::RenderTarget;
    hdrDesc.keepInitialState = true;
    hdrDesc.setClearValue(nvrhi::Color(0.0f, 0.0f, 0.0f, 0.0f)).setUseClearValue(true);
    m_HdrColor = nvrhiDevice->createTexture(hdrDesc);

    nvrhi::TextureDesc depthDesc;
    depthDesc.width = w;
    depthDesc.height = h;
    depthDesc.format = nvrhi::Format::D32;
    depthDesc.isRenderTarget = true;
    depthDesc.initialState = nvrhi::ResourceStates::DepthWrite;
    depthDesc.keepInitialState = true;
    depthDesc.setClearValue(nvrhi::Color(1.0f, 0.0f, 0.0f, 0.0f)).setUseClearValue(true);
    m_ViewportDepth = nvrhiDevice->createTexture(depthDesc);

    nvrhi::TextureDesc colorDesc;
    colorDesc.width = w;
    colorDesc.height = h;
    colorDesc.format = nvrhi::Format::RGBA8_UNORM;
    colorDesc.isRenderTarget = true;
    colorDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    colorDesc.keepInitialState = true;
    colorDesc.setClearValue(nvrhi::Color(0.05f, 0.05f, 0.06f, 1.0f)).setUseClearValue(true);
    m_ViewportColor = nvrhiDevice->createTexture(colorDesc);

    nvrhi::FramebufferDesc hdrFbDesc;
    hdrFbDesc.addColorAttachment(m_HdrColor);
    hdrFbDesc.setDepthAttachment(m_ViewportDepth);
    m_HdrFramebuffer = nvrhiDevice->createFramebuffer(hdrFbDesc);

    nvrhi::FramebufferDesc depthFbDesc;
    depthFbDesc.setDepthAttachment(m_ViewportDepth);
    m_DepthOnlyFramebuffer = nvrhiDevice->createFramebuffer(depthFbDesc);

    nvrhi::FramebufferDesc vpFbDesc;
    vpFbDesc.addColorAttachment(m_ViewportColor);
    m_ViewportFramebuffer = nvrhiDevice->createFramebuffer(vpFbDesc);

    if (m_SceneManager.GetBlitSampler() && m_SceneManager.GetBlitBindingLayout())
    {
        nvrhi::BindingSetDesc blitSetDesc;
        blitSetDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(0, m_HdrColor));
        blitSetDesc.addItem(nvrhi::BindingSetItem::Sampler(1, m_SceneManager.GetBlitSampler()));
        m_BlitBindingSet = nvrhiDevice->createBindingSet(blitSetDesc, m_SceneManager.GetBlitBindingLayout());
        m_SplatEditor.SetDepthTexture(m_ViewportDepth.Get(), m_SceneManager.GetBlitSampler());
    }
}

void Application::SetupUI()
{
    ui::AboutInfo about;
    about.version = "1.0.0";
    about.gpuName = m_Context->GetDeviceName();
    about.vramGB = static_cast<double>(m_Context->GetDeviceLocalVRAMBytes()) / (1024.0 * 1024.0 * 1024.0);
    about.vulkanVersion = m_Context->GetVulkanApiVersionString();
    m_UIManager.SetAboutInfo(std::move(about));

    m_UIManager.SetFileCallbacks({
        [this]() {
            RequestWithUnsavedGuard("You have unsaved changes. Save project before opening another PLY?",
                [this]() { m_OpenFileDialogRequested = true; });
        },
        [this]() {
            RequestWithUnsavedGuard("You have unsaved changes. Save project before opening another project?",
                [this]() { m_OpenProjectDialogRequested = true; });
        },
        [this]() { m_SaveProjectRequested = true; },
        [this]() { m_SaveProjectAsRequested = true; },
        [this]() { m_ExportPlyDialogRequested = true; },
        [this]() { m_ScreenshotDialogRequested = true; },
        [this]() { RequestExit(); },
        [this]() { return m_SceneManager.IsLoaded(); },
        [this]() { return m_SceneManager.IsBusy(); },
        [this]() -> const std::vector<std::string>& { return m_Config.recentFiles; },
        [this](const std::string& path) {
            RequestWithUnsavedGuard("You have unsaved changes. Save project before opening the selected file?",
                [this, path]() { OpenPathWithVramCheck(path); });
        },
        [this]() {
            m_Config.recentFiles.clear();
            m_Config.Save();
        }
    });

    m_UIManager.SetEditCallbacks({
        [this]() { m_SplatEditor.QueueUndo(); },
        [this]() { m_SplatEditor.QueueRedo(); },
        [this]() { return m_SplatEditor.CanUndo(); },
        [this]() { return m_SplatEditor.CanRedo(); },
    });

    m_UIManager.SetPreferencesCallbacks({
        [this]() { return m_Config.theme == ThemeMode::Light; },
        [this](bool light) {
            m_Config.theme = light ? ThemeMode::Light : ThemeMode::Dark;
            ui::ApplyTheme(light);
            m_Config.Save();
        },
        [this]() { return m_CameraController->GetSpeed(); },
        [this](float s) { m_CameraController->SetSpeed(s); },
        [this]() { return m_CameraController->GetSensitivity(); },
        [this](float s) { m_CameraController->SetSensitivity(s); },
        []() { utils::OpenDirectoryInExplorer(utils::GetAppDataDir()); }
    });

    auto toggleFPSMode = [this]() {
        if (!m_FPSController->IsActive())
            m_CameraController->CancelNavigation();
        m_FPSController->Toggle(m_CurrentModel);
    };

    auto rebuildVoxels = [this]() {
        if (m_SceneManager.IsLoaded() && !m_SceneManager.GetScene().gaussians.empty())
        {
            m_VoxelGrid.Build(m_SceneManager.GetScene().gaussians, m_VoxelSettings);
            m_FPSController->OnSceneLoaded(m_CurrentModel);
        }
    };

    m_ViewportPanel = m_UIManager.RegisterPanel<ui::ViewportPanel>();
    m_ViewportPanel->SetEditorContext(&m_SplatEditor, &m_ToolManager);
    m_ViewportPanel->SetPhysicsContext(m_FPSController.get(), &m_VoxelGrid, toggleFPSMode);
    m_ViewportPanel->SetCropContext(&m_CropSettings);
    m_ViewportPanel->SetScreenshotCallback([this]() { m_ScreenshotDialogRequested = true; });

    m_UIManager.RegisterPanel<ui::ScenePanel>(m_SceneInfo);

    m_InspectorPanel = m_UIManager.RegisterPanel<ui::InspectorPanel>(m_RenderSettings, m_Camera);
    m_InspectorPanel->SetEditorContext(&m_SplatEditor, &m_ToolManager);
    m_InspectorPanel->SetPhysicsContext(m_FPSController.get(), &m_VoxelGrid, &m_VoxelSettings, toggleFPSMode, rebuildVoxels);
    m_InspectorPanel->SetCropContext(&m_CropSettings, [this]() { FitCropToBounds(); }, [this]() {
        if (m_CropSettings.shape != CropShape::None)
        {
            m_SplatEditor.QueueDeleteOutsideCrop(m_CropSettings);
            m_CropSettings.shape = CropShape::None;
            m_CropDirty = true;
            SetStatus("Applied crop (deleted clipped splats). Undo with Ctrl+Z.", false);
        }
    });
    m_InspectorPanel->SetBookmarkContext(
        &m_CameraBookmarks,
        [this](const ui::CameraBookmark& bm) { m_CameraController->AnimateTo(bm.position, bm.yaw, bm.pitch); },
        [this]() { ++m_BookmarkRevision; });

    m_StatsPanel = m_UIManager.RegisterPanel<ui::StatsPanel>();
}

void Application::SetStatus(const std::string& msg, bool isError, float duration)
{
    m_StatusMessage = msg;
    m_StatusIsError = isError;
    m_StatusMessageTimer = duration;
    if (isError)
        GS_LOG_ERROR(msg);
}

bool Application::HasUnsavedChanges() const
{
    return m_SceneManager.IsLoaded() && (
        m_SplatEditor.IsDirty() ||
        m_MeasureTool->GetRevision() != m_SavedMeasureRevision ||
        m_BookmarkRevision != m_SavedBookmarkRevision);
}

void Application::RequestWithUnsavedGuard(const std::string& prompt, std::function<void()> action)
{
    if (!HasUnsavedChanges())
    {
        action();
        return;
    }

    m_UIManager.RequestUnsavedChangesModal(
        prompt,
        [this, action]() {
            if (SaveProject(false))
                action();
        },
        [action]() {
            action();
        });
}

void Application::RequestExit()
{
    RequestWithUnsavedGuard(
        "You have unsaved changes. Save project before exiting?",
        [this]() {
            m_ForceClose = true;
            glfwSetWindowShouldClose(m_Window->GetHandle(), GLFW_TRUE);
        });
}

void Application::OpenPathWithVramCheck(const std::string& path)
{
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::path(path), ec) || ec)
    {
        m_UIManager.RequestErrorModal("File Not Found", "The file could not be found:\n" + path);
        return;
    }

    if (IsProjectPath(path))
    {
        OpenProjectInternal(path);
        return;
    }

    size_t vertexCount = 0;
    int shDegree = 0;
    const uint64_t totalVram = m_Context->GetDeviceLocalVRAMBytes();
    if (totalVram > 0 && PLYLoader::PeekHeaderInfo(path, vertexCount, shDegree))
    {
        const uint64_t estimatedBytes = static_cast<uint64_t>(vertexCount) * 210ULL;
        const uint64_t threshold = static_cast<uint64_t>(static_cast<double>(totalVram) * 0.85);
        if (estimatedBytes > threshold)
        {
            const double estGB = static_cast<double>(estimatedBytes) / (1024.0 * 1024.0 * 1024.0);
            const double vramGB = static_cast<double>(totalVram) / (1024.0 * 1024.0 * 1024.0);
            std::ostringstream oss;
            oss.precision(2);
            oss << std::fixed
                << "This scene has " << vertexCount << " gaussians (SH" << shDegree << ").\n"
                << "Estimated GPU memory: ~" << estGB << " GB\n"
                << "Device VRAM: " << vramGB << " GB\n\n"
                << "Loading it may cause severe slowdowns or out-of-memory errors. Continue?";
            m_UIManager.RequestConfirmModal(
                "High VRAM Warning",
                oss.str(),
                "Load Anyway",
                [this, path]() { OpenPLYInternal(path); });
            return;
        }
    }

    OpenPLYInternal(path);
}

void Application::OpenPLYInternal(const std::string& path)
{
    m_PendingProjectData.reset();
    m_SceneInfo.filePath = path;
    m_SceneInfo.fileName = std::filesystem::path(path).filename().string();
    m_SceneInfo.isLoading = true;
    m_SceneInfo.loadProgress = 0.0f;
    m_Config.AddRecentFile(path);
    m_Config.Save();
    m_SceneManager.StartAsyncLoad(path, m_VoxelSettings, m_SplatEditor);
}

void Application::OpenProjectInternal(const std::string& projectPath)
{
    if (projectPath.empty() || m_SceneManager.IsBusy())
        return;

    ProjectData loaded;
    std::string err;
    if (!ProjectFile::Load(projectPath, loaded, err))
    {
        m_UIManager.RequestErrorModal("Failed to Open Project", err);
        return;
    }

    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::path(loaded.plyPath), ec) || ec)
    {
        m_UIManager.RequestErrorModal("Source PLY Missing", "The source PLY referenced by this project was not found:\n" + loaded.plyPath);
        return;
    }

    m_CurrentProjectPath = projectPath;
    m_VoxelSettings = loaded.voxelSettings;
    m_SceneInfo.filePath = loaded.plyPath;
    m_SceneInfo.fileName = std::filesystem::path(loaded.plyPath).filename().string();
    m_SceneInfo.isLoading = true;
    m_SceneInfo.loadProgress = 0.0f;
    m_Config.AddRecentFile(projectPath);
    m_Config.Save();
    m_PendingProjectData = std::move(loaded);
    m_SceneManager.StartAsyncLoad(m_PendingProjectData->plyPath, m_VoxelSettings, m_SplatEditor);
}

bool Application::SaveProject(bool forceSaveAs)
{
    if (!m_SceneManager.IsLoaded() || m_SceneManager.IsBusy())
        return false;

    std::string targetPath = m_CurrentProjectPath;
    if (forceSaveAs || targetPath.empty())
    {
        std::string defaultName;
        if (!m_CurrentProjectPath.empty())
            defaultName = std::filesystem::path(m_CurrentProjectPath).filename().string();
        else if (!m_SceneInfo.fileName.empty())
            defaultName = std::filesystem::path(m_SceneInfo.fileName).stem().string() + ".gaussia";

        targetPath = utils::SaveProjectFileDialog(defaultName, m_Config.lastDirectory);
        if (targetPath.empty())
            return false;
    }

    std::vector<uint32_t> states;
    if (!m_SplatEditor.ReadbackState(states))
    {
        m_UIManager.RequestErrorModal("Save Failed", "Failed to read splat edit state from GPU.");
        return false;
    }

    ProjectData data;
    data.plyPath = m_SceneInfo.filePath;
    data.sourceGaussianCount = m_SceneManager.GetScene().gaussians.size();
    data.cameraPos = m_Camera.GetPosition();
    data.cameraYaw = m_Camera.GetYaw();
    data.cameraPitch = m_Camera.GetPitch();
    data.renderSettings = m_RenderSettings;
    data.voxelSettings = m_VoxelSettings;
    data.cropSettings = m_CropSettings;
    data.bookmarks = m_CameraBookmarks;
    data.xray = m_SplatEditor.IsXRay();
    data.measureUnitScale = m_MeasureTool->GetUnitScale();
    data.measureUnitIndex = m_MeasureTool->GetUnitIndex();
    data.measureShowComponents = m_MeasureTool->GetShowComponents();
    data.distances = m_MeasureTool->GetMeasurements();
    data.polylines = m_MeasureTool->GetPolylines();
    data.angles = m_MeasureTool->GetAngles();
    data.deletedRanges = ProjectFile::EncodeStateRanges(states, editor::StateDeleted);
    data.hiddenRanges = ProjectFile::EncodeStateRanges(states, editor::StateHidden);

    std::string err;
    if (!ProjectFile::Save(targetPath, data, err))
    {
        m_UIManager.RequestErrorModal("Save Failed", err);
        return false;
    }

    m_CurrentProjectPath = targetPath;
    m_Config.AddRecentFile(targetPath);
    m_Config.Save();
    m_SplatEditor.MarkSaved();
    m_SavedMeasureRevision = m_MeasureTool->GetRevision();
    m_SavedBookmarkRevision = m_BookmarkRevision;
    SetStatus("Saved project: " + std::filesystem::path(targetPath).filename().string(), false);
    return true;
}

void Application::UpdateWindowTitle()
{
    const bool dirty = HasUnsavedChanges();
    std::string displayName;
    if (!m_CurrentProjectPath.empty())
        displayName = std::filesystem::path(m_CurrentProjectPath).filename().string();
    else if (!m_SceneInfo.fileName.empty())
        displayName = m_SceneInfo.fileName;

    std::string desiredTitle = "Gaussia";
    if (!displayName.empty())
        desiredTitle += " - " + displayName;
    if (dirty)
        desiredTitle += "*";

    if (desiredTitle != m_LastWindowTitle)
    {
        m_Window->SetTitle(desiredTitle);
        m_LastWindowTitle = desiredTitle;
    }
}

glm::mat4 Application::ComputeStaticModel() const
{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), m_RenderSettings.modelPosition);
    m = glm::rotate(m, glm::radians(m_RenderSettings.modelRotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(m_RenderSettings.modelRotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(m_RenderSettings.modelRotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(m_RenderSettings.modelScale));
    return m;
}

bool Application::HasNonIdentityTransform() const
{
    return glm::length(m_RenderSettings.modelPosition) > 1e-4f ||
           glm::length(m_RenderSettings.modelRotation) > 1e-3f ||
           std::fabs(m_RenderSettings.modelScale - 1.0f) > 1e-4f;
}

void Application::CenterModelToOrigin()
{
    if (!m_SceneManager.HasBounds())
        return;
    const glm::vec3 center = (m_SceneManager.GetBoundsMin() + m_SceneManager.GetBoundsMax()) * 0.5f;
    glm::mat4 rotScale = glm::rotate(glm::mat4(1.0f), glm::radians(m_RenderSettings.modelRotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
    rotScale = glm::rotate(rotScale, glm::radians(m_RenderSettings.modelRotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
    rotScale = glm::rotate(rotScale, glm::radians(m_RenderSettings.modelRotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
    rotScale = glm::scale(rotScale, glm::vec3(m_RenderSettings.modelScale));
    m_RenderSettings.modelPosition = -glm::vec3(rotScale * glm::vec4(center, 1.0f));
}

void Application::FitCropToBounds()
{
    if (!m_SceneManager.HasBounds())
        return;
    m_CropSettings.boxMin = m_SceneManager.GetBoundsMin();
    m_CropSettings.boxMax = m_SceneManager.GetBoundsMax();
    m_CropSettings.sphereCenter = (m_SceneManager.GetBoundsMin() + m_SceneManager.GetBoundsMax()) * 0.5f;
    m_CropSettings.sphereRadius = std::max(0.25f, glm::length(m_SceneManager.GetBoundsMax() - m_SceneManager.GetBoundsMin()) * 0.5f);
    m_CropDirty = true;
}

int Application::Run()
{
    float lastTime = static_cast<float>(glfwGetTime());
    bool prevTabDown = false;
    bool prevEscDown = false;

    try
    {
        while (!m_Window->ShouldClose())
        {
            const float currentTime = static_cast<float>(glfwGetTime());
            const float deltaTime = std::max(0.0001f, currentTime - lastTime);
            lastTime = currentTime;

            glfwPollEvents();

            if (m_OpenFileDialogRequested)
            {
                m_OpenFileDialogRequested = false;
                std::string path = utils::OpenPLYFileDialog(m_Config.lastDirectory);
                if (!path.empty())
                    OpenPathWithVramCheck(path);
            }
            if (m_OpenProjectDialogRequested)
            {
                m_OpenProjectDialogRequested = false;
                std::string path = utils::OpenProjectFileDialog(m_Config.lastDirectory);
                if (!path.empty())
                    OpenProjectInternal(path);
            }
            if (m_SaveProjectRequested)
            {
                m_SaveProjectRequested = false;
                SaveProject(false);
            }
            if (m_SaveProjectAsRequested)
            {
                m_SaveProjectAsRequested = false;
                SaveProject(true);
            }
            if (m_ExportPlyDialogRequested)
            {
                m_ExportPlyDialogRequested = false;
                std::string defaultName = m_SceneInfo.fileName.empty()
                    ? "export.ply"
                    : std::filesystem::path(m_SceneInfo.fileName).stem().string() + "_edited.ply";
                std::string path = utils::SavePLYFileDialog(defaultName, m_Config.lastDirectory);
                if (!path.empty())
                {
                    std::vector<uint32_t> states;
                    if (!m_SplatEditor.ReadbackState(states))
                    {
                        m_UIManager.RequestErrorModal("Export Failed", "Failed to read splat edit state from GPU.");
                    }
                    else
                    {
                        ExportOptions opts;
                        opts.modelTransform = ComputeStaticModel();
                        opts.applyTransform = HasNonIdentityTransform();
                        opts.crop = m_CropSettings;
                        std::string err;
                        if (!m_SceneManager.StartAsyncExport(path, states, opts, err))
                            m_UIManager.RequestErrorModal("Export Failed", err);
                    }
                }
            }
            if (m_ScreenshotDialogRequested)
            {
                m_ScreenshotDialogRequested = false;
                std::string defaultName = m_SceneInfo.fileName.empty()
                    ? "gaussia_screenshot.png"
                    : std::filesystem::path(m_SceneInfo.fileName).stem().string() + ".png";
                std::string path = utils::SavePNGFileDialog(defaultName, m_Config.lastDirectory);
                if (!path.empty())
                    m_PendingScreenshotPath = path;
            }

            // Poll async load
            {
                bool loadErr = false;
                std::string loadErrMsg;
                std::string loadedPath;
                std::string loadedName;
                if (m_SceneManager.PollAsyncLoad(*m_Context, m_SplatEditor, m_VoxelGrid, loadedPath, loadedName, loadErr, loadErrMsg))
                {
                    const auto& scene = m_SceneManager.GetScene();
                    m_SceneInfo.filePath = loadedPath;
                    m_SceneInfo.fileName = loadedName;
                    m_SceneInfo.gaussianCount = scene.gaussians.size();
                    m_SceneInfo.shDegree = scene.shDegree;
                    m_RenderSettings.shDegree = scene.shDegree;
                    m_RenderSettings.maxShDegree = scene.shDegree;
                    m_CropDirty = true;
                    m_FPSController->OnSceneLoaded(m_CurrentModel);

                    if (m_PendingProjectData.has_value())
                    {
                        const auto& proj = *m_PendingProjectData;
                        m_Camera.SetPosition(proj.cameraPos);
                        m_Camera.SetYawPitch(proj.cameraYaw, proj.cameraPitch);
                        m_CameraController->ClearOrbitTarget();

                        m_RenderSettings.modelPosition = proj.renderSettings.modelPosition;
                        m_RenderSettings.modelRotation = proj.renderSettings.modelRotation;
                        m_RenderSettings.rotationSpeed = proj.renderSettings.rotationSpeed;
                        m_RenderSettings.modelScale = proj.renderSettings.modelScale;
                        m_RenderSettings.gaussianScale = proj.renderSettings.gaussianScale;
                        m_RenderSettings.shDegree = std::clamp(proj.renderSettings.shDegree, 0, scene.shDegree);
                        m_RenderSettings.maxShDegree = scene.shDegree;

                        m_CropSettings = proj.cropSettings;
                        m_CropDirty = true;
                        m_CameraBookmarks = proj.bookmarks;
                        m_SavedBookmarkRevision = m_BookmarkRevision;

                        m_SplatEditor.SetXRay(proj.xray);
                        m_MeasureTool->LoadSerializedData(
                            proj.distances, proj.polylines, proj.angles,
                            proj.measureUnitScale, proj.measureUnitIndex, proj.measureShowComponents);
                        m_SavedMeasureRevision = m_MeasureTool->GetRevision();

                        if (proj.sourceGaussianCount == scene.gaussians.size())
                        {
                            std::vector<uint32_t> states(scene.gaussians.size(), 0u);
                            ProjectFile::DecodeStateRanges(static_cast<uint32_t>(scene.gaussians.size()), proj.deletedRanges, editor::StateDeleted, states);
                            ProjectFile::DecodeStateRanges(static_cast<uint32_t>(scene.gaussians.size()), proj.hiddenRanges, editor::StateHidden, states);
                            m_SplatEditor.UploadState(states);
                            SetStatus("Loaded project: " + std::filesystem::path(m_CurrentProjectPath).filename().string(), false);
                        }
                        else
                        {
                            SetStatus("Project loaded, but PLY count changed; edit mask skipped.", true, 8.0f);
                        }
                        m_PendingProjectData.reset();
                    }
                    else
                    {
                        m_CurrentProjectPath.clear();
                        m_CropSettings.shape = CropShape::None;
                        if (m_SceneManager.HasBounds())
                            FitCropToBounds();
                        m_CameraBookmarks.clear();
                        m_SavedBookmarkRevision = m_BookmarkRevision;
                        m_MeasureTool->ClearMeasurements();
                        m_SavedMeasureRevision = m_MeasureTool->GetRevision();
                    }
                }
                else if (loadErr)
                {
                    m_UIManager.RequestErrorModal("Failed to Load Scene", loadErrMsg);
                    m_PendingProjectData.reset();
                }
            }

            // Poll async export
            if (auto exp = m_SceneManager.PollAsyncExport())
            {
                if (exp->hasError)
                {
                    m_UIManager.RequestErrorModal("Export Failed", exp->errorMessage);
                }
                else
                {
                    const std::string outName = std::filesystem::path(exp->outputPath).filename().string();
                    SetStatus(
                        "Exported " + std::to_string(exp->stats.exportedCount) + " splats to " + outName +
                        " (skipped " + std::to_string(exp->stats.skippedDeleted) + " deleted)",
                        false);
                }
            }

            const auto snap = m_SceneManager.GetStatusSnapshot();
            m_SceneInfo.isLoading = snap.isLoading;
            m_SceneInfo.loadProgress = snap.progress;
            m_ViewportPanel->SetLoadingState(snap.isLoading, snap.progress, snap.stage, m_SceneInfo.fileName, snap.hasLoadError ? snap.errorMessage : std::string{});

            const bool tabDown = glfwGetKey(m_Window->GetHandle(), GLFW_KEY_TAB) == GLFW_PRESS;
            const bool escDown = glfwGetKey(m_Window->GetHandle(), GLFW_KEY_ESCAPE) == GLFW_PRESS;
            if (tabDown && !prevTabDown && !ImGui::GetIO().WantTextInput)
            {
                if (!m_FPSController->IsActive())
                    m_CameraController->CancelNavigation();
                m_FPSController->Toggle(m_CurrentModel);
            }
            if (escDown && !prevEscDown && m_FPSController->IsActive())
                m_FPSController->Exit();
            prevTabDown = tabDown;
            prevEscDown = escDown;

            const float t = static_cast<float>(glfwGetTime());
            m_StaticModel = ComputeStaticModel();
            m_CurrentModel = (m_RenderSettings.rotationSpeed != 0.0f)
                ? glm::rotate(m_StaticModel, t * m_RenderSettings.rotationSpeed, glm::vec3(0.0f, 1.0f, 0.0f))
                : m_StaticModel;

            if (m_FPSController->IsActive())
                m_FPSController->OnUpdate(deltaTime, m_CurrentModel);
            else
                m_CameraController->OnUpdate(deltaTime, m_ViewportPanel->IsHovered());
            m_UIManager.OnUpdate(deltaTime);

            if (!m_Renderer->BeginFrame(*m_Window))
                continue;

            m_ImGuiRenderer->BeginFrame();

            const uint32_t desiredW = m_ViewportPanel->GetWidth();
            const uint32_t desiredH = m_ViewportPanel->GetHeight();
            if (desiredW != m_VpWidth || desiredH != m_VpHeight)
                CreateViewportTargets(desiredW, desiredH);

            m_ViewportPanel->SetTexture(m_ViewportColor.Get());

            auto* cmd = m_Renderer->GetCommandList();
            nvrhi::IFramebuffer* currentFB = m_Renderer->GetCurrentFramebuffer();

            const float aspect = static_cast<float>(m_VpWidth) / static_cast<float>(m_VpHeight);
            const glm::mat4 modelView = m_Camera.View() * m_CurrentModel;
            const glm::mat4 proj = m_Camera.Proj(aspect);
            m_ViewportPanel->SetCameraMatrices(m_CurrentModel, modelView, proj);
            const glm::vec3 camPosLocal = glm::vec3(glm::inverse(m_CurrentModel) * glm::vec4(m_Camera.GetPosition(), 1.0f));

            m_SceneManager.RenderScene(
                cmd,
                m_HdrFramebuffer,
                m_DepthOnlyFramebuffer,
                m_ViewportFramebuffer,
                m_BlitBindingSet,
                m_SplatEditor,
                modelView,
                proj,
                camPosLocal,
                m_VpWidth,
                m_VpHeight,
                m_RenderSettings.gaussianScale,
                m_RenderSettings.shDegree,
                m_CropSettings,
                m_CropDirty);
            m_CropDirty = false;

            const size_t gaussianCount = m_SceneManager.GetScene().gaussians.size();
            m_StatsPanel->PushFrameSample(deltaTime, gaussianCount, m_VpWidth, m_VpHeight);

            if (m_StatusMessageTimer > 0.0f)
            {
                m_StatusMessageTimer = std::max(0.0f, m_StatusMessageTimer - deltaTime);
                if (m_StatusMessageTimer == 0.0f)
                {
                    m_StatusMessage.clear();
                    m_StatusIsError = false;
                }
            }

            UpdateWindowTitle();

            ui::StatusBarInfo statusInfo;
            statusInfo.fps = 1.0f / deltaTime;
            statusInfo.frameTimeMs = deltaTime * 1000.0f;
            statusInfo.gaussianCount = gaussianCount;
            statusInfo.viewportWidth = m_VpWidth;
            statusInfo.viewportHeight = m_VpHeight;
            statusInfo.isLoading = snap.isLoading || snap.isExporting;
            statusInfo.loadProgress = snap.progress;
            statusInfo.loadStage = snap.stage;
            statusInfo.statusMessage = m_StatusMessage;
            statusInfo.statusIsError = m_StatusIsError;
            statusInfo.isDirty = HasUnsavedChanges();

            m_UIManager.Render(statusInfo);

            nvrhi::utils::ClearColorAttachment(cmd, currentFB, 0, nvrhi::Color(0.075f, 0.082f, 0.094f, 1.0f));
            m_ImGuiRenderer->Render(cmd, currentFB);

            m_Renderer->EndFrame();
            m_SplatEditor.NotifyDepthPickSubmitted();

            if (!m_PendingScreenshotPath.empty())
            {
                const std::string shotPath = std::move(m_PendingScreenshotPath);
                m_PendingScreenshotPath.clear();
                std::string shotErr;
                if (SaveTextureAsPNG(m_Context->GetNVRHIDevice(), m_ViewportColor.Get(), m_VpWidth, m_VpHeight, shotPath, shotErr))
                    SetStatus("Saved screenshot: " + std::filesystem::path(shotPath).filename().string(), false);
                else
                    m_UIManager.RequestErrorModal("Screenshot Failed", shotErr);
            }
        }
    }
    catch (const vk::DeviceLostError& e)
    {
        GS_LOG_ERROR(std::string("Vulkan device lost: ") + e.what());
        utils::ShowFatalMessageBox(
            "Gaussia - GPU Error",
            "The graphics device was lost (driver crash or timeout).\nPlease check your GPU drivers and try again.\n\nLog: " + Logger::GetLogPath().string());
        return 1;
    }

    return 0;
}

} // namespace gs
