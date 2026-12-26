#include "Window.h"

#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"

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

    glfwSetWindowUserPointer(m_Handle, this); // embed our window wrapper pointer
    glfwSetFramebufferSizeCallback(m_Handle, [](GLFWwindow* win, int width, int height) 
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self)
                self->m_Resized = true;
        });

    glfwSetScrollCallback(m_Handle, [](GLFWwindow* win, double xoffset, double yoffset)
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self && self->m_ScrollCallback)
            {
                self->m_ScrollCallback(xoffset, yoffset);
            }
        });

    glfwSetWindowCloseCallback(m_Handle, [](GLFWwindow* win)
        {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(win));
            if (self && self->m_CloseCallback)
            {
                self->m_CloseCallback();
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

void Window::SetTitle(const std::string& title)
{
    if (m_Handle)
        glfwSetWindowTitle(m_Handle, title.c_str());
}
