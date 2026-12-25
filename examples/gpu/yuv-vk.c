/* yuv-vk.c - Vulkan compute on every GPU, without a window.
 *   cc -O2 -Wall -Wextra -o yuv-vk yuv-vk.c -lvulkan      (package libvulkan-dev)
 *   ./yuv-vk yuyv.spv
 * The buffers are in host-visible memory. On a discrete GPU, a production program
 * would copy them to device-local memory first.
 */
#include "bench.h"
#include <vulkan/vulkan.h>

#define VK(call) do { VkResult r_ = (call); \
	if (r_ != VK_SUCCESS) { fprintf(stderr, "%s: VkResult %d\n", #call, r_); exit(1); } } while (0)

static uint32_t spirv[65536];
static size_t spirv_size;

struct buffer { VkBuffer buf; VkDeviceMemory mem; void *map; };

static struct buffer create(VkPhysicalDevice phys, VkDevice dev, VkDeviceSize size)
{
	struct buffer b;
	VkBufferCreateInfo bi = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
				  .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT };
	VkMemoryRequirements req;
	VkPhysicalDeviceMemoryProperties mp;
	/* CACHED makes the reads of the CPU fast; all these types are also COHERENT. */
	const VkMemoryPropertyFlags base = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	int type = -1;

	VK(vkCreateBuffer(dev, &bi, NULL, &b.buf));
	vkGetBufferMemoryRequirements(dev, b.buf, &req);
	vkGetPhysicalDeviceMemoryProperties(phys, &mp);
	for (int cached = 1; cached >= 0 && type < 0; cached--) {
		VkMemoryPropertyFlags want = base | (cached ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : 0);

		for (uint32_t i = 0; i < mp.memoryTypeCount && type < 0; i++)
			if (req.memoryTypeBits & 1u << i && (mp.memoryTypes[i].propertyFlags & want) == want)
				type = i;
	}
	VkMemoryAllocateInfo ai = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
				    .memoryTypeIndex = type };

	VK(vkAllocateMemory(dev, &ai, NULL, &b.mem));
	VK(vkBindBufferMemory(dev, b.buf, b.mem, 0));
	VK(vkMapMemory(dev, b.mem, 0, VK_WHOLE_SIZE, 0, &b.map));
	return b;
}

static int run(VkPhysicalDevice phys, const uint8_t *in, uint8_t *out)
{
	VkPhysicalDeviceProperties props;
	VkQueueFamilyProperties fam[16];
	uint32_t n = 16, family = 0;

	vkGetPhysicalDeviceProperties(phys, &props);
	vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, fam);
	while (family < n && !(fam[family].queueFlags & VK_QUEUE_COMPUTE_BIT))
		family++;
	if (family == n)
		return 0;

	/* Device and queue */
	float prio = 1;
	VkDeviceQueueCreateInfo qi = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family,
				       .queueCount = 1, .pQueuePriorities = &prio };
	VkDeviceCreateInfo di = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1,
				  .pQueueCreateInfos = &qi };
	VkDevice dev;
	VkQueue queue;

	VK(vkCreateDevice(phys, &di, NULL, &dev));
	vkGetDeviceQueue(dev, family, 0, &queue);
	struct buffer a = create(phys, dev, IN_SIZE), b = create(phys, dev, OUT_SIZE);

	/* The interface of the shader: two storage buffers */
	VkDescriptorSetLayoutBinding bind[2] = {
		{ 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL },
		{ 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL } };
	VkDescriptorSetLayoutCreateInfo li = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
					       .bindingCount = 2, .pBindings = bind };
	VkDescriptorSetLayout set_layout;

	VK(vkCreateDescriptorSetLayout(dev, &li, NULL, &set_layout));
	VkPipelineLayoutCreateInfo pli = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
					   .pSetLayouts = &set_layout };
	VkPipelineLayout layout;

	VK(vkCreatePipelineLayout(dev, &pli, NULL, &layout));

	/* The pipeline: the driver compiles SPIR-V to machine code here */
	VkShaderModuleCreateInfo si = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = spirv_size,
					.pCode = spirv };
	VkShaderModule shader;

	VK(vkCreateShaderModule(dev, &si, NULL, &shader));
	VkComputePipelineCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = layout,
		.stage = { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			   .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = shader, .pName = "main" } };
	VkPipeline pipe;

	VK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &ci, NULL, &pipe));

	/* Descriptors: which buffers the shader uses */
	VkDescriptorPoolSize ps = { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 };
	VkDescriptorPoolCreateInfo dpi = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1,
					   .poolSizeCount = 1, .pPoolSizes = &ps };
	VkDescriptorPool pool;
	VkDescriptorSet set;

	VK(vkCreateDescriptorPool(dev, &dpi, NULL, &pool));
	VkDescriptorSetAllocateInfo dai = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool,
					    .descriptorSetCount = 1, .pSetLayouts = &set_layout };

	VK(vkAllocateDescriptorSets(dev, &dai, &set));
	VkDescriptorBufferInfo info[2] = { { a.buf, 0, VK_WHOLE_SIZE }, { b.buf, 0, VK_WHOLE_SIZE } };
	VkWriteDescriptorSet wr = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 2,
				    .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = info };

	vkUpdateDescriptorSets(dev, 1, &wr, 0, NULL);

	/* The command buffer is recorded once and submitted many times */
	VkCommandPoolCreateInfo cpi = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family };
	VkCommandPool cpool;
	VkCommandBuffer cmd;

	VK(vkCreateCommandPool(dev, &cpi, NULL, &cpool));
	VkCommandBufferAllocateInfo cai = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cpool,
					    .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
	VkCommandBufferBeginInfo begin = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	VkMemoryBarrier to_host = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
				    .dstAccessMask = VK_ACCESS_HOST_READ_BIT };

	VK(vkAllocateCommandBuffers(dev, &cai, &cmd));
	VK(vkBeginCommandBuffer(cmd, &begin));
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, NULL);
	vkCmdDispatch(cmd, (W * H / 2 + 255) / 256, 1, 1);
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &to_host,
			     0, NULL, 0, NULL);
	VK(vkEndCommandBuffer(cmd));

	VkFenceCreateInfo fi = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
	VkFence fence;
	VkSubmitInfo sub = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd };
	double t = 0, run_ms = 0;

	VK(vkCreateFence(dev, &fi, NULL, &fence));
	for (int i = -1; i < RUNS; i++) {
		if (i == 0)
			t = now_ms(), run_ms = 0;
		memcpy(a.map, in, IN_SIZE);
		double k = now_ms();

		VK(vkQueueSubmit(queue, 1, &sub, fence));
		VK(vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX));
		VK(vkResetFences(dev, 1, &fence));
		run_ms += now_ms() - k;
		memcpy(out, b.map, OUT_SIZE);
	}
	t = (now_ms() - t) / RUNS;
	char label[300];

	snprintf(label, sizeof(label), "Vulkan compute, %s", props.deviceName);
	int bad = report(label, in, out, t, run_ms / RUNS);

	vkDestroyFence(dev, fence, NULL), vkDestroyCommandPool(dev, cpool, NULL);
	vkDestroyDescriptorPool(dev, pool, NULL), vkDestroyPipeline(dev, pipe, NULL);
	vkDestroyShaderModule(dev, shader, NULL), vkDestroyPipelineLayout(dev, layout, NULL);
	vkDestroyDescriptorSetLayout(dev, set_layout, NULL);
	vkDestroyBuffer(dev, a.buf, NULL), vkFreeMemory(dev, a.mem, NULL);
	vkDestroyBuffer(dev, b.buf, NULL), vkFreeMemory(dev, b.mem, NULL);
	vkDestroyDevice(dev, NULL);
	return bad;
}

int main(int argc, char **argv)
{
	uint8_t *in = make_frame(), *out = malloc(OUT_SIZE);
	FILE *f = fopen(argc > 1 ? argv[1] : "yuyv.spv", "rb");
	VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_1 };
	VkInstanceCreateInfo ii = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app };
	VkInstance inst;
	VkPhysicalDevice phys[8];
	uint32_t n = 8;
	int bad = 0;

	if (!f || !(spirv_size = fread(spirv, 1, sizeof(spirv), f)))
		return perror("SPIR-V file"), 1;
	fclose(f);
	VK(vkCreateInstance(&ii, NULL, &inst));
	VkResult r = vkEnumeratePhysicalDevices(inst, &n, phys);

	if (r != VK_SUCCESS && r != VK_INCOMPLETE)
		return fputs("no Vulkan device\n", stderr), 1;
	for (uint32_t i = 0; i < n; i++)
		bad |= run(phys[i], in, out);
	vkDestroyInstance(inst, NULL);
	return bad;
}
