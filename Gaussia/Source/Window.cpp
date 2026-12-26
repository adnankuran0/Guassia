#include "Window.h"

#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include "GLFW/glfw3native.h"
#include <windows.h>
#endif

using namespace gs;

Window::Window(unsigned int width, unsigned int height, const std::string& name)
{
    glfwInit();

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    m_Handle = glfwCreateWindow(width, height, name.c_str(), nullptr, nullptr);
    if (!m_Handle)
    {
        glfwTerminate();
        return;
    }

#ifdef _WIN32
    HWND hwnd = glfwGetWin32Window(m_Handle);
    if (hwnd)
    {
        HICON hIconBig = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
        HICON hIconSmall = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
        if (hIconBig)
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIconBig));
        if (hIconSmall)
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIconSmall));
    }
#endif

    glfwSetWindowUserPointer(m_Handle, this);
    glfwSetFramebufferSizeCallback(m_Handle, [](GLFWwindow* win, int /*w*/, int /*h*/)
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self)
                self->m_Resized = true;
        });

    glfwSetScrollCallback(m_Handle, [](GLFWwindow* win, double xoffset, double yoffset)
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self && self->m_ScrollCallback)
                self->m_ScrollCallback(xoffset, yoffset);
        });

    glfwSetWindowCloseCallback(m_Handle, [](GLFWwindow* win)
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self && self->m_CloseCallback)
                self->m_CloseCallback();
        });

    glfwSetDropCallback(m_Handle, [](GLFWwindow* win, int count, const char** paths)
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self && self->m_DropCallback && count > 0 && paths)
            {
                std::vector<std::string> dropped;
                dropped.reserve(static_cast<size_t>(count));
                for (int i = 0; i < count; ++i)
                {
                    if (paths[i])
                        dropped.emplace_back(paths[i]);
                }
                self->m_DropCallback(dropped);
            }
        });
}

Window::~Window()
{
    Destroy();
}

void Window::GetFramebufferSize(int* width, int* height)
{
    glfwGetFramebufferSize(m_Handle, width, height);
}

void Window::GetWindowSize(int* width, int* height) const
{
    if (m_Handle)
        glfwGetWindowSize(m_Handle, width, height);
}

bool Window::IsMaximized() const
{
    return m_Handle && glfwGetWindowAttrib(m_Handle, GLFW_MAXIMIZED) == GLFW_TRUE;
}

void Window::Maximize()
{
    if (m_Handle)
        glfwMaximizeWindow(m_Handle);
}

void Window::SetTitle(const std::string& title)
{
    if (m_Handle)
        glfwSetWindowTitle(m_Handle, title.c_str());
}
