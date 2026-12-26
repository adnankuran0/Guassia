#pragma once
#include "GraphicsContext.h"
#include "Swapchain.h"
#include "Window.h"

namespace gs {

struct FrameData
{
	nvrhi::CommandListHandle commandList;
	vk::Semaphore imageAvailableSemaphore;
	vk::Semaphore renderFinishedSemaphore;
	nvrhi::EventQueryHandle frameFence;
};

class Renderer
{
public:
	Renderer(GraphicsContext& context, Swapchain& swapchain);
	~Renderer();
	bool BeginFrame(Window& window);
	void EndFrame();
	nvrhi::ICommandList* GetCommandList();
	nvrhi::IFramebuffer* GetCurrentFramebuffer();

	static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;
private:
	std::array<FrameData, MAX_FRAMES_IN_FLIGHT> m_Frames;

	uint32_t m_CurrentFrame = 0;
	uint32_t m_ImageIndex = 0;

	GraphicsContext& m_Context;
	Swapchain& m_Swapchain;
};

}