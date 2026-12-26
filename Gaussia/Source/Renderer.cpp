#include "Renderer.h"

using namespace gs;

Renderer::Renderer(GraphicsContext& context, Swapchain& swapchain) : m_Context(context), m_Swapchain(swapchain)
{
	auto nvrhiDevice = context.GetNVRHIDevice();
	auto device = context.GetDevice();

	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
	{
		m_Frames[i].commandList = nvrhiDevice->createCommandList();
		m_Frames[i].imageAvailableSemaphore = device.createSemaphore({});
		m_Frames[i].renderFinishedSemaphore = device.createSemaphore({});
		m_Frames[i].frameFence = nvrhiDevice->createEventQuery();
	}
}

Renderer::~Renderer()
{
	auto device = m_Context.GetDevice();
	device.waitIdle();
	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
	{
		device.destroySemaphore(m_Frames[i].renderFinishedSemaphore);
		device.destroySemaphore(m_Frames[i].imageAvailableSemaphore);
	}

}

bool Renderer::BeginFrame(Window& window)
{
	int fbW = 0, fbH = 0;
	window.GetFramebufferSize(&fbW, &fbH);
	if (fbW == 0 || fbH == 0)
		return false;

	if (window.WasResized())
	{
		window.ResetResizedFlag();
		m_Swapchain.Recreate();
		return false;
	}

	auto nvrhiDevice = m_Context.GetNVRHIDevice();
	FrameData& current = m_Frames[m_CurrentFrame];

	nvrhiDevice->waitEventQuery(current.frameFence);
	nvrhiDevice->resetEventQuery(current.frameFence);

	vk::Result acquireRes = vk::Result::eSuccess;
	try
	{
		acquireRes = m_Context.GetDevice().acquireNextImageKHR(
			m_Swapchain.GetHandle(), UINT64_MAX, current.imageAvailableSemaphore, nullptr, &m_ImageIndex);
	}
	catch (const vk::OutOfDateKHRError&)
	{
		m_Swapchain.Recreate();
		return false;
	}

	if (acquireRes == vk::Result::eErrorOutOfDateKHR)
	{
		m_Swapchain.Recreate();
		return false;
	}
	if (acquireRes != vk::Result::eSuccess && acquireRes != vk::Result::eSuboptimalKHR)
		return false;

	current.commandList->open();
	return true;
}

void Renderer::EndFrame()
{
	FrameData& current = m_Frames[m_CurrentFrame];
	current.commandList->close();

	auto nvrhiDevice = m_Context.GetNVRHIDevice();

	nvrhi::vulkan::IDevice* vkNvrhiDevice = static_cast<nvrhi::vulkan::IDevice*>(nvrhiDevice.Get());
	vkNvrhiDevice->queueWaitForSemaphore(nvrhi::CommandQueue::Graphics, current.imageAvailableSemaphore, 0);
	vkNvrhiDevice->queueSignalSemaphore(nvrhi::CommandQueue::Graphics, current.renderFinishedSemaphore, 0);

	nvrhiDevice->executeCommandList(current.commandList);

	nvrhiDevice->setEventQuery(current.frameFence, nvrhi::CommandQueue::Graphics);

	vk::SwapchainKHR scHandle = m_Swapchain.GetHandle();
	vk::PresentInfoKHR presentInfo{};
	presentInfo.waitSemaphoreCount = 1;
	presentInfo.pWaitSemaphores = &current.renderFinishedSemaphore;
	presentInfo.swapchainCount = 1;
	presentInfo.pSwapchains = &scHandle;
	presentInfo.pImageIndices = &m_ImageIndex;

	try
	{
		vk::Result presRes = m_Context.GetGraphicsQueue().presentKHR(presentInfo);
		if (presRes == vk::Result::eSuboptimalKHR)
			m_Swapchain.Recreate();
	}
	catch (const vk::OutOfDateKHRError&)
	{
		m_Swapchain.Recreate();
	}

	nvrhiDevice->runGarbageCollection();

	m_CurrentFrame = (m_CurrentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

nvrhi::ICommandList* Renderer::GetCommandList()
{
	return m_Frames[m_CurrentFrame].commandList;
}

nvrhi::IFramebuffer* Renderer::GetCurrentFramebuffer()
{
	return m_Swapchain.GetFramebuffer(m_ImageIndex);
}
