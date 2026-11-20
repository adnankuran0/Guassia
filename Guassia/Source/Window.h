#pragma once
#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include <string>

namespace gs {

class Window
{
public:
	Window(unsigned int width, unsigned int height, const std::string& name);
	~Window();
	Window(const Window&) = delete;
	Window& operator=(const Window&) = delete;

	void GetFramebufferSize(int* width, int* height);
	bool ShouldClose() { return glfwWindowShouldClose(m_Handle); }
	void Destroy() { glfwDestroyWindow(m_Handle); }
	bool WasResized() { return m_Resized; }
	void ResetResizedFlag() { m_Resized = false; }

	GLFWwindow* GetHandle() const { return m_Handle; }
private:
	GLFWwindow* m_Handle = nullptr;
	bool m_Resized = false;

};

}