#ifndef __VTF_Z_UTILS_HPP_INCLUDED__
#define __VTF_Z_UTILS_HPP_INCLUDED__

#include <cstddef>
#include <optional>
#include <ostream>
#include <type_traits>
#include "vtfZDeletable.hpp"
#include "vtfVkUtils.hpp"
#include "vtfZBarriers.hpp"
#include "vtfExtensions.hpp"
#include "vtfTemplateUtils.hpp"
#if SYSTEM_OS_LINUX == 1
  #include "demangle.hpp"
#endif

#if SYSTEM_OS_WINDOWS == 1
 #if SHARED_LIBRARY == 1
  #define SHARED_RESOURCE __declspec(dllexport)
 #else
  #define SHARED_RESOURCE __declspec(dllimport)
 #endif
#else
 #define SHARED_RESOURCE extern
#endif

namespace vtf
{

class VertexInput;

Version getVulkanImplVersion (std::optional<ZInstance> instance = {});

#if VTF_AS_DLL
struct VtfAppSharedObject
{
	VkPhysicalDevice phys;
	VkInstance instance;
	VkDevice device;
	uint32_t instanceID;
	uint32_t deviceID; // physical device index
	uint32_t graphicsQueueFamilyIndex;
	uint32_t computeQueueFamilyIndex;
	strings requiredInstanceExtensions;
	ZPhysicalDevice zPhys;
	ZInstance zInstance;
	ZDevice zDevice;
	using Key = std::pair<uint32_t, uint32_t>;
	using Map = std::map<Key, std::shared_ptr<VtfAppSharedObject>>;
	static add_ref<Map> get();
};
#endif // VTF_AS_DLL

ZDevice			getSharedDevice ();
ZInstance		getSharedInstance ();
ZPhysicalDevice	getSharedPhysicalDevice ();

strings			upgradeInstanceExtensions (add_cref<strings> desiredExtensions);
ZInstance		createInstance (const char*							appName,
								VkAllocationCallbacksPtr			callbacks,
								const strings&						desiredLayers = {},
								const strings&						desiredExtensions = {},
								uint32_t							apiVersion = VK_API_VERSION_1_1,
								bool								enableDebugPrintf = false);
Version			getVulkanImplVersion		(std::optional<ZInstance> instance);
ZPhysicalDevice	getPhysicalDeviceByIndex	(ZInstance									instance,
											 uint32_t									physicalDeviceIndex);
ZPhysicalDevice selectPhysicalDevice		(const int									proposedDeviceIndex,
											 ZInstance									instance,
											 add_cref<strings>							requiredExtensions = {},
											 ZSurfaceKHR								surface = ZSurfaceKHR());

strings			upgradeDeviceExtensions (add_cref<strings> desiredExtensions);
typedef std::function<void(add_ref<DeviceCaps>)> OnEnablingFeatures;
ZDevice			createLogicalDevice	(ZPhysicalDevice		physDevice,
									 OnEnablingFeatures		onEnablingFeatures,
									 ZSurfaceKHR			surface = ZSurfaceKHR(),
									 bool					enableDebugPrintf = false);
add_cref<VkPhysicalDeviceProperties> deviceGetPhysicalProperties (add_cref<ZDevice> device);
add_cref<VkPhysicalDeviceProperties> deviceGetPhysicalProperties (add_cref<ZPhysicalDevice> device);
VkPhysicalDeviceProperties			 deviceGetPhysicalProperties2 (add_cref<ZPhysicalDevice> device, add_ptr<void> pNext = nullptr);
add_cref<VkPhysicalDeviceLimits>	 deviceGetPhysicalLimits (add_cref<ZDevice> device);
add_cref<VkPhysicalDeviceLimits>	 deviceGetPhysicalLimits (add_cref<ZPhysicalDevice> device);
VkPhysicalDeviceFeatures2			 deviceGetPhysicalFeatures2 (ZPhysicalDevice device, void* pNext = nullptr);
ZPhysicalDevice	deviceGetPhysicalDevice (ZDevice device);
VkResult		deviceWaitIdle (ZDevice device, bool raiseException = true);
ZInstance		deviceGetInstance (ZPhysicalDevice device);
ZInstance		deviceGetInstance (ZDevice device);
uint32_t		findQueueFamilyIndex	(ZPhysicalDevice device, VkQueueFlagBits bit);
ZQueue			deviceGetNextQueue		(ZDevice device, VkQueueFlags queueFlags, bool mustSupportSurface);
uint32_t		queueGetFamilyIndex		(ZQueue queue);
uint32_t		queueGetIndex			(ZQueue queue);
VkQueueFlags	queueGetFlags			(ZQueue queue);
bool			queueSupportSwapchain	(ZQueue queue);
uint32_t		enumerateSwapchainImages (ZDevice device, VkSwapchainKHR swapchain, add_ref<std::vector<VkImage>> images);
std::vector<uint32_t> findSurfaceSupportedQueueFamilyIndices (VkPhysicalDevice physDevice, ZSurfaceKHR surface);

struct ZException
{
};
struct ZVulkanResultException : public ZException, public std::runtime_error
{
	ZVulkanResultException (VkResult res, add_cref<std::string> msg)
		: ZException(), std::runtime_error(msg), m_result(res) {}
	VkResult getResult () const { return m_result; }
private:
	const VkResult m_result;
};

ZFence			createFence		(ZDevice device, bool signaled = false);
VkResult		waitForFence	(ZFence fence, uint64_t timeout = UINT64_MAX, bool assertOnFail = true);
void			resetFence		(ZFence fence);
bool			fenceStatus		(ZFence fence);
void			waitForFences	(std::initializer_list<ZFence> fences, uint64_t timeout = UINT64_MAX);
void			resetFences		(std::initializer_list<ZFence> fences);
void			waitForFences	(std::vector<ZFence> fences, uint64_t timeout = UINT64_MAX);
void			resetFences		(std::vector<ZFence> fences);
bool			fenceStatus		(ZFence fence);
ZSemaphore		createSemaphore	(ZDevice device);

ZQueryPool		createQueryPool	(ZDevice device, VkQueryType type, VkQueryPipelineStatisticFlags stats,
								 uint32_t count = 1u, VkQueryPoolCreateFlags flags = 0);

ZShaderModule	createShaderModule (ZDevice device, VkShaderStageFlagBits stage,
                                    add_cptr<uint32_t> pCode, size_t codeSize, add_cref<std::string> entryName);
ZShaderModule	createShaderModule (ZDevice device, VkShaderStageFlagBits stage,
                                    add_cref<std::vector<char>> base64Code, add_cref<std::string> entryName = "main");

ZFramebuffer	createFramebuffer (ZRenderPass renderPass, add_cref<VkExtent2D> size,
									add_cref<std::vector<ZImageView>> attachments, uint32_t viewCount = INVALID_UINT32);
ZFramebuffer	createFramebuffer (ZRenderPass renderPass, uint32_t width, uint32_t height,
									add_cref<std::vector<ZImageView>> attachments, uint32_t viewCount = INVALID_UINT32);
ZFramebuffer	createFramebuffer (ZRenderPass renderPass, add_cref<VkExtent2D> size, span::span<const ZImageView> attachments);


struct ZRenderPassBeginInfo : protected VkRenderPassBeginInfo
{
	ZRenderPassBeginInfo (ZCommandBuffer, ZFramebuffer, uint32_t subpass, VkSubpassContents);
	ZRenderPassBeginInfo (ZCommandBuffer, ZRenderPass, ZFramebuffer, uint32_t subpass, VkSubpassContents);
	VkRenderPassBeginInfo operator ()() const;
	ZCommandBuffer		getCommandBuffer	() const { return m_cmdBuffer; }
	ZFramebuffer		getFramebuffer		() const { return m_framebuffer; }
	ZRenderPass			getRenderPass		() const { return m_renderPass; }
	uint32_t			consumeSubpass		() { return m_subpass++; }
	uint32_t			getSubpass			() const { return m_subpass; }
	VkSubpassContents	getContents			() const { return m_contents; }
protected:
	ZCommandBuffer		m_cmdBuffer;
	ZFramebuffer		m_framebuffer;
	ZRenderPass			m_renderPass;
	uint32_t			m_subpass;
	VkSubpassContents	m_contents;
};

ZRenderPass		framebufferGetRenderPass (ZFramebuffer framebuffer);
ZImageView		framebufferGetView (ZFramebuffer framebuffer, uint32_t index = 0);
ZImage			framebufferGetImage	(ZFramebuffer framebuffer, uint32_t index = 0);
VkExtent2D		framebufferGetSize (ZFramebuffer framebuffer);

VkFormat		selectBestDepthStencilFormat (ZPhysicalDevice					device,
											  std::initializer_list<VkFormat>	formats,
											  VkImageTiling						imageTiling,
											  VkFormatFeatureFlags				featuresFlags);

bool			pointInTriangle2D (const Vec2& p, const Vec2& p0, const Vec2& p1, const Vec2& p2, bool bar = false);
bool			pointInTriangle2D (const Vec3& p, const Vec3& p0, const Vec3& p1, const Vec3& p2, bool bar = false);
bool			pointInTriangle2D (const Vec4& p, const Vec4& p0, const Vec4& p1, const Vec4& p2, bool bar = false);

uint32_t enumeratePhysicalDevices (ZInstance instance, std::vector<VkPhysicalDevice>& devices);
add_ref<std::ostream> printPhysicalDevice (ZInstance instance, VkPhysicalDevice device,
											add_ref<std::ostream> str, uint32_t deviceIndex = INVALID_UINT32);
add_ref<std::ostream> printPhysicalDevices (ZInstance instance, add_ref<std::ostream> str);
strings enumerateDeviceExtensions(ZInstance instance, VkPhysicalDevice device, const strings& layerNames);


/*
template<class PixelType, class MapFun>
std::ostream& printImageLeveled (ZCommandPool commandPool, ZImage image, MapFun&& mapFun, std::ostream& str = std::cout)
{
	ZBuffer		buffer			= createBuffer(image);
	copyImageToBuffer(commandPool, image, buffer);
	auto		pixels			= readBuffer<PixelType>(buffer);
	const auto	ci				= viewportImage.getParam<VkImageCreateInfo>();

	int			levelOffset		= 0;
	int			width			= ci.extent.width;
	int			height			= ci.extent.height;
	const int	availableLevels = ci.mipLevels;

	str << "printImageLeveled::pixelCount: " << pixels.size() << std::endl;

	for (int level = 0; level < availableLevels; ++level)
	{
		str << "Level: " << level << " " << width << "x" << height << ' ' << " pixels: " << pixels.size() << std::endl;

		for (int y = height-1; y >= 0; --y)
		{
			for (int x = 0; x < width; ++x)
			{
				auto px = pixels[((y * width) + x) + levelOffset];
				str << mapFun(px) << ' ';
				//std::cout << px << ' ';
			}
			str << std::endl;
		}
		levelOffset += (width * height);
		width /= 2;
		height /= 2;
	}

	str << "Offset: " << levelOffset << std::endl;
	return str;
}
*/

} // namespace vtf

#endif // __VTF_Z_UTILS_HPP_INCLUDED__
