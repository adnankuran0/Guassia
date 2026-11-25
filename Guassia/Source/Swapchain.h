#pragma once
#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"

namespace gs {

class GraphicsContext;
class Window;

struct FrameData
{

};

class Swapchain
{
public:
	Swapchain(GraphicsContext& context, Window& window);
	~Swapchain();
	Swapchain(const Swapchain&) = delete;
	Swapchain& operator=(const Swapchain&) = delete;
	void Recreate();
	vk::SwapchainKHR GetHandle() const { return m_Swapchain; }
	vk::Extent2D GetExtent() const { return m_Extent; }
	nvrhi::IFramebuffer* GetFramebuffer(uint32_t index) const { return m_Framebuffers[index].Get(); }
	nvrhi::TextureHandle GetDepthTexture() { return m_DepthTexture; }
	uint32_t GetImageCount() const { return static_cast<uint32_t>(m_Framebuffers.size()); }


private:
	void Create(vk::SwapchainKHR oldSwapchain);
	void DestroyResources();

private:
	Window& m_Window;
	GraphicsContext& m_Context;

	vk::SwapchainKHR m_Swapchain;
	vk::Extent2D m_Extent;
	std::vector<nvrhi::TextureHandle> m_Textures;
	std::vector<nvrhi::FramebufferHandle> m_Framebuffers;
	nvrhi::TextureHandle m_DepthTexture;
};

};