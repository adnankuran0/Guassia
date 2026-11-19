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

}

Window::~Window()
{
    Destroy();
}

void Window::GetFramebufferSize(int* width, int* height)
{
    glfwGetFramebufferSize(m_Handle, width, height);
}
