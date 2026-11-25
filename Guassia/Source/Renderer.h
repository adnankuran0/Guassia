#pragma once
#include "GraphicsContext.h"
#include "Swapchain.h"
#include "Window.h"

namespace gs {

class Renderer
{
public:
	Renderer(GraphicsContext& context, Swapchain& swapchain);
	~Renderer();
	bool BeginFrame(Window& window);
	void EndFrame();
	nvrhi::ICommandList* GetCommandList();
	nvrhi::IFramebuffer* GetCurrentFramebuffer();

private:

	nvrhi::CommandListHandle m_CommandList;
	vk::Semaphore m_ImageAvailableSemaphore;
	vk::Semaphore m_RenderFinishedSemaphore;
	uint32_t m_ImageIndex = 0;

	GraphicsContext& m_Context;
	Swapchain& m_Swapchain;
};

}