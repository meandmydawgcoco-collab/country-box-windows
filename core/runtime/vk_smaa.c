// Country-Box Windows: SMAA 1x on the present path (gfx_window.c present_image), asked for in RecompLauncher ("we need
// a SMAA in order to remove those jagged edge"). MP4_SMAA=off|high|ultra (the SMAA presets of the same names)|max, live.
//
// The three passes of the reference implementation (Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro,
// Diego Gutierrez: https://github.com/iryoku/smaa, MIT, runtime/shaders/smaa/LICENSE.txt), its SMAA.hlsl through the
// GLSL 4 path and its AreaTex / SearchTex tables, all unmodified (runtime/shaders/smaa/; the passes in
// runtime/shaders/smaa_pass.glsl):
//   1. luma edge detection: the game's picture, read through a non-sRGB view (gamma-encoded values) -> edges (RG8);
//   2. blending weights: the edges, AreaTex and SearchTex -> weights (RGBA8);
//   3. neighbourhood blending: the picture through its own view (an sRGB picture is decoded, so the blend is done in
//      linear light) and the weights -> an image of the picture's size and format (the attachment encodes it again).
// Max (issue #3) is Ultra and a fourth pass, runtime/shaders/smaa_soften.frag (our own):
//   4. pixels that stand out from their neighbourhood are blended across their strongest edge: the pixel-wide jaggies of
//      cut-out leaves and grass, which SMAA leaves alone. Reads 3's result, writes a second image like it.
// The result takes the picture's place for the rest of the present: FSR (EASU, RCAS, the colour setting) or the
// bilinear blit, then the host menu. So SMAA works on the image the game finished, its HUD included (the game draws
// the HUD into it), at the game's render resolution (docked 1080p or handheld 720p), before any scaling, sharpening or
// colour change; the menu and the performance overlay are drawn after it and stay untouched.
//
// Off (the default) records nothing and creates nothing: the present is the one without this file. The first frame
// with SMAA on creates the pipelines and uploads the two tables in its own command buffer. The images are shared by
// all slots, like vk_fsr.c's: each frame's first barriers order its writes after the previous frame's reads (one
// queue). The source views of slot s are destroyed when slot s records again (present_image waited for its fence).
// GPU cost: two timestamps around the passes; the mean of the first 600 frames after each change of preset or size
// goes to the log ("vk: SMAA ... ms GPU per frame").
#include "gfx.h"
#include "vk.h"

#include <string.h>

#include "cfg.h"
#include "host.h"
#include "shaders/smaa/AreaTex.h"
#include "shaders/smaa/SearchTex.h"
#include "smaa_blend_high_frag_spv.h"
#include "smaa_blend_high_vert_spv.h"
#include "smaa_blend_ultra_frag_spv.h"
#include "smaa_blend_ultra_vert_spv.h"
#include "smaa_edge_high_frag_spv.h"
#include "smaa_edge_ultra_frag_spv.h"
#include "smaa_edge_vert_spv.h"
#include "smaa_neighbor_frag_spv.h"
#include "smaa_neighbor_vert_spv.h"
#include "smaa_soften_frag_spv.h"

#define SLOTS 8
#define TIME_FRAMES 600
enum { Q_HIGH, Q_ULTRA, Q_MAX, NQ };
enum { I_EDGES, I_WEIGHTS, I_OUT, I_SOFT, NI };   // I_SOFT: Max's result, made when Max is on

static const char *const q_names[NQ] = {"High", "Ultra", "Max"};

static struct {
    int tried, ok, failed_fmt;
    PFN_vkCmdPushDescriptorSetKHR push;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout layout;
    VkSampler sampler;
    VkPipeline edge[NQ], blend[NQ], neighbor, soften;   // edge, blend: High and Ultra (Max uses Ultra's)
    VkFormat neighbor_fmt;          // the output format the neighbour and soften pipelines were made for
    VkImage lut[2];                 // AreaTex (RG8 160x560), SearchTex (R8 64x16)
    VmaAllocation lut_alloc[2];
    VkImageView lut_view[2];
    VkBuffer staging;               // their bytes, kept until release (the first frame's copy reads it)
    VmaAllocation staging_alloc;
    int lut_ready;
    VkImage img[NI];
    VmaAllocation alloc[NI];
    VkImageView view[NI];
    VkImageView out_gamma;          // I_OUT through the picture's non-sRGB twin, for Max's luma
    uint32_t w, h;
    int cw, ch;                     // the picture's crop in them, at the last frame
    int32_t crop[4];                // its first and last x, y (smaa_soften.frag)
    VkFormat fmt;
    VkImageView src_view[SLOTS][2]; // the gamma (non-sRGB) and linear views each slot's last frame read
    VkQueryPool qp;                 // 2 timestamps per slot
    double ns_per_tick;
    uint64_t tmask;
    int q_pending[SLOTS], q_quality[SLOTS];
    double t_sum;
    int t_n, t_quality, t_done;
    int logged;
} S;

// MP4_SMAA as a preset index; -1 off
static int quality(void) {
    const char *v = cfg_value("MP4_SMAA");
    if (!v) return -1;
    if (!strcmp(v, "high")) return Q_HIGH;
    if (!strcmp(v, "ultra")) return Q_ULTRA;
    if (!strcmp(v, "max")) return Q_MAX;
    return -1;
}

static VkShaderModule module(VkCtx *c, const uint32_t *code, size_t size) {
    VkShaderModuleCreateInfo mi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(c->device, &mi, NULL, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    return m;
}

// One full-image triangle (no vertex input) into one colour attachment of format fmt; viewport and scissor dynamic.
static VkPipeline make_pipeline(VkCtx *c, const uint32_t *vs, size_t vs_size, const uint32_t *fs, size_t fs_size,
                                VkFormat fmt) {
    VkShaderModule v = module(c, vs, vs_size), f = module(c, fs, fs_size);
    VkPipeline p = VK_NULL_HANDLE;
    if (v && f) {
        VkPipelineShaderStageCreateInfo st[2] = {
            {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
             .module = v, .pName = "main"},
            {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
             .module = f, .pName = "main"}};
        VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
                                                     .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
                                                .viewportCount = 1, .scissorCount = 1};
        VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
                                                     .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE,
                                                     .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.0f};
        VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
                                                   .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
        VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                                                    VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT};
        VkPipelineColorBlendStateCreateInfo cbs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                                   .attachmentCount = 1, .pAttachments = &ba};
        VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
                                               .dynamicStateCount = 2, .pDynamicStates = dyn};
        VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
                                            .colorAttachmentCount = 1, .pColorAttachmentFormats = &fmt};
        VkGraphicsPipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri,
                                           .stageCount = 2, .pStages = st, .pVertexInputState = &vi,
                                           .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs,
                                           .pMultisampleState = &ms, .pColorBlendState = &cbs, .pDynamicState = &ds,
                                           .layout = S.layout};
        if (vkCreateGraphicsPipelines(c->device, VK_NULL_HANDLE, 1, &ci, NULL, &p) != VK_SUCCESS) p = VK_NULL_HANDLE;
    }
    if (v) vkDestroyShaderModule(c->device, v, NULL);
    if (f) vkDestroyShaderModule(c->device, f, NULL);
    return p;
}

static int make_image(VkCtx *c, VkImage *img, VmaAllocation *alloc, VkImageView *view, VkFormat fmt, uint32_t w,
                      uint32_t h, VkImageUsageFlags usage, VkImageCreateFlags flags) {
    VkImageCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .flags = flags, .imageType = VK_IMAGE_TYPE_2D,
                            .format = fmt, .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1,
                            .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage};
    VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
    if (vmaCreateImage(c->vma, &ci, &ai, img, alloc, NULL) != VK_SUCCESS) {
        *img = VK_NULL_HANDLE;
        return 0;
    }
    VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = *img,
                                .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fmt,
                                .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(c->device, &vi, NULL, view) != VK_SUCCESS) {
        *view = VK_NULL_HANDLE;
        vmaDestroyImage(c->vma, *img, *alloc);
        *img = VK_NULL_HANDLE;
        return 0;
    }
    return 1;
}

static void free_image(VkCtx *c, int i) {
    if (i == I_OUT && S.out_gamma) {
        vkDestroyImageView(c->device, S.out_gamma, NULL);
        S.out_gamma = VK_NULL_HANDLE;
    }
    if (S.view[i]) vkDestroyImageView(c->device, S.view[i], NULL);
    if (S.img[i]) vmaDestroyImage(c->vma, S.img[i], S.alloc[i]);
    S.view[i] = VK_NULL_HANDLE;
    S.img[i] = VK_NULL_HANDLE;
}

static int init(VkCtx *c) {
    S.tried = 1;
    S.push = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(c->device, "vkCmdPushDescriptorSetKHR");
    if (!S.push) {
        rt_log("vk: SMAA off: no VK_KHR_push_descriptor");
        return 0;
    }
    VkDescriptorSetLayoutBinding b[3];
    for (int i = 0; i < 3; i++)
        b[i] = (VkDescriptorSetLayoutBinding){.binding = (uint32_t)i,
                                              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                              .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT};
    VkDescriptorSetLayoutCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                           .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR,
                                           .bindingCount = 3, .pBindings = b};
    VkPushConstantRange pr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
    VkPipelineLayoutCreateInfo li = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
                                     .pSetLayouts = &S.dsl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
    // SMAA samples everything bilinearly at level 0 (the reference's LinearSampler); its "point" reads hit texel centres
    VkSamplerCreateInfo si = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR,
                              .minFilter = VK_FILTER_LINEAR, .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                              .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                              .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                              .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .maxLod = 0};
    if (vkCreateDescriptorSetLayout(c->device, &dci, NULL, &S.dsl) != VK_SUCCESS ||
        vkCreatePipelineLayout(c->device, &li, NULL, &S.layout) != VK_SUCCESS ||
        vkCreateSampler(c->device, &si, NULL, &S.sampler) != VK_SUCCESS ||
        !(S.edge[Q_HIGH] = make_pipeline(c, smaa_edge_vert_spv, sizeof smaa_edge_vert_spv, smaa_edge_high_frag_spv,
                                         sizeof smaa_edge_high_frag_spv, VK_FORMAT_R8G8_UNORM)) ||
        !(S.edge[Q_ULTRA] = make_pipeline(c, smaa_edge_vert_spv, sizeof smaa_edge_vert_spv, smaa_edge_ultra_frag_spv,
                                          sizeof smaa_edge_ultra_frag_spv, VK_FORMAT_R8G8_UNORM)) ||
        !(S.blend[Q_HIGH] = make_pipeline(c, smaa_blend_high_vert_spv, sizeof smaa_blend_high_vert_spv,
                                          smaa_blend_high_frag_spv, sizeof smaa_blend_high_frag_spv,
                                          VK_FORMAT_R8G8B8A8_UNORM)) ||
        !(S.blend[Q_ULTRA] = make_pipeline(c, smaa_blend_ultra_vert_spv, sizeof smaa_blend_ultra_vert_spv,
                                           smaa_blend_ultra_frag_spv, sizeof smaa_blend_ultra_frag_spv,
                                           VK_FORMAT_R8G8B8A8_UNORM))) {
        rt_log("vk: SMAA off: its pipelines could not be created");
        return 0;
    }
    // the two tables: a staging buffer the first frame copies from
    VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = AREATEX_SIZE + SEARCHTEX_SIZE,
                             .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
    VmaAllocationCreateInfo bai = {.usage = VMA_MEMORY_USAGE_AUTO,
                                   .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                            VMA_ALLOCATION_CREATE_MAPPED_BIT};
    VmaAllocationInfo info;
    if (vmaCreateBuffer(c->vma, &bi, &bai, &S.staging, &S.staging_alloc, &info) != VK_SUCCESS || !info.pMappedData) {
        S.staging = VK_NULL_HANDLE;
        rt_log("vk: SMAA off: no memory for its tables");
        return 0;
    }
    memcpy(info.pMappedData, areaTexBytes, AREATEX_SIZE);
    memcpy((uint8_t *)info.pMappedData + AREATEX_SIZE, searchTexBytes, SEARCHTEX_SIZE);
    vmaFlushAllocation(c->vma, S.staging_alloc, 0, VK_WHOLE_SIZE);
    VkImageUsageFlags lu = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!make_image(c, &S.lut[0], &S.lut_alloc[0], &S.lut_view[0], VK_FORMAT_R8G8_UNORM, AREATEX_WIDTH, AREATEX_HEIGHT,
                    lu, 0) ||
        !make_image(c, &S.lut[1], &S.lut_alloc[1], &S.lut_view[1], VK_FORMAT_R8_UNORM, SEARCHTEX_WIDTH,
                    SEARCHTEX_HEIGHT, lu, 0)) {
        rt_log("vk: SMAA off: its tables could not be created");
        return 0;
    }
    // GPU timestamps, when the queue has them
    uint32_t nf = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(c->phys, &nf, NULL);
    VkQueueFamilyProperties qf[16];
    if (nf > 16) nf = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(c->phys, &nf, qf);
    uint32_t bits = c->gfx_family < nf ? qf[c->gfx_family].timestampValidBits : 0;
    VkQueryPoolCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP,
                                .queryCount = 2 * SLOTS};
    if (!bits || vkCreateQueryPool(c->device, &qi, NULL, &S.qp) != VK_SUCCESS) S.qp = VK_NULL_HANDLE;
    S.ns_per_tick = c->props.limits.timestampPeriod;
    S.tmask = bits >= 64 ? ~0ull : (1ull << bits) - 1;
    rt_log("vk: SMAA 1x ready for the present (%s)", S.qp ? "GPU time measured" : "no GPU timestamps");
    return S.ok = 1;
}

// The edges, weights and output images for a w x h picture of format fmt, and the neighbour pipeline for fmt; with max,
// also what the fourth pass needs
static int ensure_images(VkCtx *c, uint32_t w, uint32_t h, VkFormat fmt, VkFormat gamma_fmt, int max) {
    if (S.img[I_OUT] && (!max || S.img[I_SOFT]) && S.w == w && S.h == h && S.fmt == fmt) return 1;
    if (S.failed_fmt == (int)fmt) return 0;
    // earlier presents may still read the old images: vkDeviceWaitIdle needs every queue externally synchronized,
    // so it holds the queue lock like a submission
    vk_queue_lock();
    vkDeviceWaitIdle(c->device);
    vk_queue_unlock();
    for (int i = 0; i < NI; i++) free_image(c, i);
    S.w = S.h = 0;
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(c->phys, fmt, &fp);
    VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                                VK_FORMAT_FEATURE_BLIT_SRC_BIT;
    if ((fp.optimalTilingFeatures & need) != need) {
        S.failed_fmt = (int)fmt;
        rt_log("vk: SMAA off: the picture's format %d cannot be drawn to here", (int)fmt);
        return 0;
    }
    if (S.neighbor && S.neighbor_fmt != fmt) {
        vkDestroyPipeline(c->device, S.neighbor, NULL);
        S.neighbor = VK_NULL_HANDLE;
        if (S.soften) vkDestroyPipeline(c->device, S.soften, NULL);
        S.soften = VK_NULL_HANDLE;
    }
    if (!S.neighbor) {
        S.neighbor = make_pipeline(c, smaa_neighbor_vert_spv, sizeof smaa_neighbor_vert_spv, smaa_neighbor_frag_spv,
                                   sizeof smaa_neighbor_frag_spv, fmt);
        S.neighbor_fmt = fmt;
    }
    if (max && !S.soften)
        S.soften = make_pipeline(c, smaa_neighbor_vert_spv, sizeof smaa_neighbor_vert_spv, smaa_soften_frag_spv,
                                 sizeof smaa_soften_frag_spv, fmt);
    VkImageViewCreateInfo gi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                .format = gamma_fmt, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkImageUsageFlags att = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    // the output stands in for the game's image: FSR views it in its UNORM twin (MUTABLE_FORMAT), the blit reads it
    if (!S.neighbor || (max && !S.soften) ||
        !make_image(c, &S.img[I_EDGES], &S.alloc[I_EDGES], &S.view[I_EDGES], VK_FORMAT_R8G8_UNORM, w, h, att, 0) ||
        !make_image(c, &S.img[I_WEIGHTS], &S.alloc[I_WEIGHTS], &S.view[I_WEIGHTS], VK_FORMAT_R8G8B8A8_UNORM, w, h, att, 0) ||
        !make_image(c, &S.img[I_OUT], &S.alloc[I_OUT], &S.view[I_OUT], fmt, w, h, att | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT) ||
        (max && (gi.image = S.img[I_OUT],
                 vkCreateImageView(c->device, &gi, NULL, &S.out_gamma) != VK_SUCCESS ||
                 !make_image(c, &S.img[I_SOFT], &S.alloc[I_SOFT], &S.view[I_SOFT], fmt, w, h,
                             att | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT)))) {
        for (int i = 0; i < NI; i++) free_image(c, i);
        S.failed_fmt = (int)fmt;
        rt_log("vk: SMAA off: its %ux%u images could not be created", w, h);
        return 0;
    }
    S.w = w, S.h = h, S.fmt = fmt;
    S.t_done = 0, S.t_n = 0, S.t_sum = 0;   // a new size: time it again
    return 1;
}

static void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 ss,
                    VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    VkImageMemoryBarrier2 b = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = ss, .srcAccessMask = sa,
                               .dstStageMask = ds, .dstAccessMask = da, .oldLayout = from, .newLayout = to,
                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                               .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img,
                               .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkDependencyInfo d = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1,
                          .pImageMemoryBarriers = &b};
    vkCmdPipelineBarrier2(cb, &d);
}

static void upload_tables(VkCommandBuffer cb) {
    const VkPipelineStageFlags2 XF = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    for (int i = 0; i < 2; i++) {
        barrier(cb, S.lut[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                XF, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy r = {.bufferOffset = i ? AREATEX_SIZE : 0,
                               .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                               .imageExtent = {i ? SEARCHTEX_WIDTH : AREATEX_WIDTH, i ? SEARCHTEX_HEIGHT : AREATEX_HEIGHT, 1}};
        vkCmdCopyBufferToImage(cb, S.staging, S.lut[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        barrier(cb, S.lut[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, XF,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    S.lut_ready = 1;
}

// One pass: draw the triangle into target (cleared to 0 over the whole image when clear) with the fragments inside
// scissor, reading the n views in (each in the layout layouts[i]).
static void pass(VkCommandBuffer cb, VkPipeline p, VkImageView target, int clear, const VkRect2D *scissor, int n,
                 const VkImageView *in, const VkImageLayout *layouts) {
    VkRenderingAttachmentInfo ca = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = target,
                                    .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                    .loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                    .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    VkRenderingInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {S.w, S.h}},
                          .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ca};
    vkCmdBeginRendering(cb, &ri);
    VkDescriptorImageInfo ii[3];
    VkWriteDescriptorSet w[3];
    for (int i = 0; i < n; i++) {
        ii[i] = (VkDescriptorImageInfo){S.sampler, in[i], layouts[i]};
        w[i] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = (uint32_t)i,
                                      .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                      .pImageInfo = &ii[i]};
    }
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    rec_push(S.push, cb, VK_PIPELINE_BIND_POINT_GRAPHICS, S.layout, 0, (uint32_t)n, w);
    float metrics[4] = {1.0f / (float)S.w, 1.0f / (float)S.h, (float)S.w, (float)S.h};
    vkCmdPushConstants(cb, S.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof metrics, metrics);
    vkCmdPushConstants(cb, S.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 16, sizeof S.crop, S.crop);
    VkViewport vp = {0, 0, (float)S.w, (float)S.h, 0, 1};
    vkCmdSetViewport(cb, 0, 1, &vp);
    vkCmdSetScissor(cb, 0, 1, scissor);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRendering(cb);
}

// The previous frame of this slot is done (present_image waited for its fence): its two timestamps are in
static void take_time(VkCtx *c, unsigned slot) {
    if (!S.q_pending[slot]) return;
    S.q_pending[slot] = 0;
    uint64_t r[4];
    if (vkGetQueryPoolResults(c->device, S.qp, 2 * slot, 2, sizeof r, r, 16,
                              VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT) != VK_SUCCESS ||
        !r[1] || !r[3] || S.q_quality[slot] != S.t_quality || S.t_done)
        return;
    S.t_sum += (double)((r[2] - r[0]) & S.tmask) * S.ns_per_tick / 1e6;
    if (++S.t_n == TIME_FRAMES) {
        rt_log("vk: SMAA (%s) on a %dx%d picture: %.3f ms GPU per frame (mean of %d)", q_names[S.t_quality], S.cw, S.ch,
               S.t_sum / TIME_FRAMES, TIME_FRAMES);
        S.t_done = 1;
    }
}

VkImage vk_smaa_record(VkCommandBuffer cb, unsigned slot, VkImage src, VkFormat fmt, VkFormat gamma_fmt, int w, int h,
                       const int crop[4]) {
    int q = quality();
    if (q < 0 || !src || w <= 0 || h <= 0 || !fmt) return VK_NULL_HANDLE;
    VkCtx *c = vk_ctx();
    if (!S.tried) init(c);
    if (!S.ok || !ensure_images(c, (uint32_t)w, (uint32_t)h, fmt, gamma_fmt, q == Q_MAX)) return VK_NULL_HANDLE;
    slot %= SLOTS;
    // the gamma view (edge detection) and the picture's own view (the blend); one view when they are the same format
    for (int i = 0; i < 2; i++) {
        if (S.src_view[slot][i]) vkDestroyImageView(c->device, S.src_view[slot][i], NULL);
        S.src_view[slot][i] = VK_NULL_HANDLE;
    }
    int views = gamma_fmt != fmt ? 2 : 1;
    for (int i = 0; i < views; i++) {
        VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = src,
                                    .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = i ? fmt : gamma_fmt,
                                    .components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                                                   VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_ONE},
                                    .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(c->device, &vi, NULL, &S.src_view[slot][i]) != VK_SUCCESS) {
            S.src_view[slot][i] = VK_NULL_HANDLE;
            return VK_NULL_HANDLE;
        }
    }
    S.cw = crop[2], S.ch = crop[3];
    S.crop[0] = crop[0], S.crop[1] = crop[1], S.crop[2] = crop[0] + crop[2] - 1, S.crop[3] = crop[1] + crop[3] - 1;
    int preset = q == Q_MAX ? Q_ULTRA : q;
    VkImageView gamma = S.src_view[slot][0], linear = S.src_view[slot][views - 1];
    if (S.logged != q + 1) {   // once per preset change
        S.logged = q + 1;
        rt_log("vk: SMAA (%s) on the %dx%d picture (crop %dx%d at %d,%d, format %d%s)", q_names[q], w, h, crop[2],
               crop[3], crop[0], crop[1], (int)fmt, views == 2 ? ", blended in linear light" : "");
    }
    if (S.qp) {
        take_time(c, slot);
        if (S.t_quality != q) S.t_quality = q, S.t_done = 0, S.t_n = 0, S.t_sum = 0;
        vkCmdResetQueryPool(cb, S.qp, 2 * slot, 2);
        vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, S.qp, 2 * slot);
    }
    if (!S.lut_ready) upload_tables(cb);
    const VkPipelineStageFlags2 FS = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                OUT = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                ALL = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    const VkAccessFlags2 RD = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, WR = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    // the game's writes to the source become visible to the passes; the previous frame's reads of the three images
    // finish before this frame writes them
    barrier(cb, src, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, ALL, VK_ACCESS_2_MEMORY_WRITE_BIT, FS, RD);
    for (int i = 0; i < NI; i++)
        if (S.img[i]) barrier(cb, S.img[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, ALL, 0, OUT, WR);
    // the edges and weights only where the picture is (its crop), cleared everywhere; the blend over the whole image
    // (no weights outside the crop: a copy there)
    VkRect2D in_crop = {{crop[0], crop[1]}, {(uint32_t)crop[2], (uint32_t)crop[3]}}, all = {{0, 0}, {S.w, S.h}};
    VkImageLayout gen = VK_IMAGE_LAYOUT_GENERAL, ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    pass(cb, S.edge[preset], S.view[I_EDGES], 1, &in_crop, 1, &gamma, &gen);
    barrier(cb, S.img[I_EDGES], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, ro, OUT, WR, FS, RD);
    VkImageView bin[3] = {S.view[I_EDGES], S.lut_view[0], S.lut_view[1]};
    VkImageLayout bl[3] = {ro, ro, ro};
    pass(cb, S.blend[preset], S.view[I_WEIGHTS], 1, &in_crop, 3, bin, bl);
    barrier(cb, S.img[I_WEIGHTS], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, ro, OUT, WR, FS, RD);
    VkImageView nin[2] = {linear, S.view[I_WEIGHTS]};
    VkImageLayout nl[2] = {gen, ro};
    pass(cb, S.neighbor, S.view[I_OUT], 0, &all, 2, nin, nl);
    int out = I_OUT;
    if (q == Q_MAX) {
        out = I_SOFT;
        barrier(cb, S.img[I_OUT], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, ro, OUT, WR, FS, RD);
        VkImageView sin[2] = {S.out_gamma, S.view[I_OUT]};
        VkImageLayout sl[2] = {ro, ro};
        pass(cb, S.soften, S.view[I_SOFT], 0, &all, 2, sin, sl);
    }
    // the result is read in GENERAL by FSR (compute) or the blit (transfer), like the game's image
    barrier(cb, S.img[out], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, gen, OUT, WR, ALL,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT);
    // later submissions that write the source wait for these reads
    barrier(cb, src, gen, gen, FS, 0, ALL, 0);
    if (S.qp) {
        vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, S.qp, 2 * slot + 1);
        S.q_pending[slot] = 1;
        S.q_quality[slot] = q;
    }
    return S.img[out];
}

void vk_smaa_release(void) {
    VkCtx *c = vk_ctx();
    if (!c || !S.tried) return;
    for (int i = 0; i < NI; i++) free_image(c, i);
    for (int s = 0; s < SLOTS; s++)
        for (int i = 0; i < 2; i++)
            if (S.src_view[s][i]) vkDestroyImageView(c->device, S.src_view[s][i], NULL);
    for (int i = 0; i < 2; i++) {
        if (S.lut_view[i]) vkDestroyImageView(c->device, S.lut_view[i], NULL);
        if (S.lut[i]) vmaDestroyImage(c->vma, S.lut[i], S.lut_alloc[i]);
    }
    if (S.staging) vmaDestroyBuffer(c->vma, S.staging, S.staging_alloc);
    for (int q = 0; q < NQ; q++) {
        if (S.edge[q]) vkDestroyPipeline(c->device, S.edge[q], NULL);
        if (S.blend[q]) vkDestroyPipeline(c->device, S.blend[q], NULL);
    }
    if (S.neighbor) vkDestroyPipeline(c->device, S.neighbor, NULL);
    if (S.soften) vkDestroyPipeline(c->device, S.soften, NULL);
    if (S.qp) vkDestroyQueryPool(c->device, S.qp, NULL);
    if (S.sampler) vkDestroySampler(c->device, S.sampler, NULL);
    if (S.layout) vkDestroyPipelineLayout(c->device, S.layout, NULL);
    if (S.dsl) vkDestroyDescriptorSetLayout(c->device, S.dsl, NULL);
    memset(&S, 0, sizeof S);
}
