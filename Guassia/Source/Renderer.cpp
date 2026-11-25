#include "Renderer.h"

using namespace gs;

Renderer::Renderer(GraphicsContext& context, Swapchain& swapchain) : m_Context(context), m_Swapchain(swapchain)
{
	m_CommandList = context.GetNVRHIDevice()->createCommandList();
	m_ImageAvailableSemaphore = context.GetDevice().createSemaphore({});
	m_RenderFinishedSemaphore = context.GetDevice().createSemaphore({});
}

Renderer::~Renderer()
{
	auto device = m_Context.GetDevice();
	device.waitIdle();
	device.destroySemaphore(m_RenderFinishedSemaphore);
	device.destroySemaphore(m_ImageAvailableSemaphore);


}

bool Renderer::BeginFrame(Window& window)
{
	if (window.WasResized())
	{
		window.ResetResizedFlag();
		m_Swapchain.Recreate();
		return false;
	}

	vk::Result acquireRes = m_Context.GetDevice().acquireNextImageKHR(
		m_Swapchain.GetHandle(), UINT64_MAX, m_ImageAvailableSemaphore, nullptr, &m_ImageIndex);
	if (acquireRes != vk::Result::eSuccess && acquireRes != vk::Result::eSuboptimalKHR)
		return false;

	m_CommandList->open();
	return true;

}

void Renderer::EndFrame()
{
	m_CommandList->close();

	auto nvrhiDevice = m_Context.GetNVRHIDevice();

	nvrhi::vulkan::IDevice* vkNvrhiDevice = static_cast<nvrhi::vulkan::IDevice*>(nvrhiDevice.Get());
	vkNvrhiDevice->queueWaitForSemaphore(nvrhi::CommandQueue::Graphics, m_ImageAvailableSemaphore, 0);
	vkNvrhiDevice->queueSignalSemaphore(nvrhi::CommandQueue::Graphics, m_RenderFinishedSemaphore, 0);

	nvrhiDevice->executeCommandList(m_CommandList);

	vk::SwapchainKHR scHandle = m_Swapchain.GetHandle();
	vk::PresentInfoKHR presentInfo{};
	presentInfo.waitSemaphoreCount = 1;
	presentInfo.pWaitSemaphores = &m_RenderFinishedSemaphore;
	presentInfo.swapchainCount = 1;
	presentInfo.pSwapchains = &scHandle;
	presentInfo.pImageIndices = &m_ImageIndex;

	(void)m_Context.GetGraphicsQueue().presentKHR(presentInfo);
	nvrhiDevice->waitForIdle();
}

nvrhi::ICommandList* Renderer::GetCommandList()
{
	return m_CommandList;
}

nvrhi::IFramebuffer* Renderer::GetCurrentFramebuffer()
{
	return m_Swapchain.GetFramebuffer(m_ImageIndex);
}
