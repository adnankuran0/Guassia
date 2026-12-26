#pragma once
#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include <string>
#include <functional>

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

	void SetTitle(const std::string& title);
	void SetScrollCallback(std::function<void(double, double)> callback) { m_ScrollCallback = callback; }
	void SetCloseCallback(std::function<void()> callback) { m_CloseCallback = std::move(callback); }

private:
	GLFWwindow* m_Handle = nullptr;
	bool m_Resized = false;
	std::function<void(double, double)> m_ScrollCallback;
	std::function<void()> m_CloseCallback;

};

}