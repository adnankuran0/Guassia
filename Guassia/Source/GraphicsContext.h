#pragma once
#include <cstdint>
#include <string>
#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"

namespace gs {

class Window;

class GraphicsContext
{
public:
	GraphicsContext(Window& window);
	~GraphicsContext();
	GraphicsContext(const GraphicsContext&) = delete;
	GraphicsContext& operator=(const GraphicsContext&) = delete;

	vk::SurfaceKHR GetSurface() const { return m_Surface; }
	vk::Device GetDevice() const { return m_Device; }
	vk::PhysicalDevice GetPhysicalDevice() const { return m_PhysicalDevice; }
	nvrhi::DeviceHandle GetNVRHIDevice() const { return m_NvrhiDevice; }
	vk::Queue GetGraphicsQueue() const { return m_GraphicsQueue; }
	const std::string& GetDeviceName() const { return m_DeviceName; }
	uint64_t GetDeviceLocalVRAMBytes() const { return m_DeviceLocalVRAMBytes; }
	std::string GetVulkanApiVersionString() const { return m_VulkanApiVersionStr; }

private:
	Window& m_Window;

	vk::detail::DynamicLoader m_DynamicLoader;
	vk::Instance m_Instance;
	vk::SurfaceKHR m_Surface;
	vk::PhysicalDevice m_PhysicalDevice;
	vk::Device m_Device;
	vk::Queue m_GraphicsQueue;
	nvrhi::DeviceHandle m_NvrhiDevice;

	uint32_t m_GraphicsQueueFamily = UINT32_MAX;
	std::string m_DeviceName = "Unknown GPU";
	uint64_t m_DeviceLocalVRAMBytes = 0;
	std::string m_VulkanApiVersionStr = "1.3";

};

};


