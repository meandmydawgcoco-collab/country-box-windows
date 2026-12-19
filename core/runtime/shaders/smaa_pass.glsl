// Country-Box Windows: SMAA 1x on the finished game picture (runtime/vk_smaa.c). The three passes of Jorge Jimenez
// et al.'s reference implementation, smaa/SMAA.hlsl (unmodified, MIT, smaa/LICENSE.txt), through its GLSL 4 path.
// Each smaa_<pass>[_<preset>].<stage> file defines the pass (SMAA_PASS_EDGE, SMAA_PASS_BLEND, SMAA_PASS_NEIGHBOR),
// the preset where the pass depends on it (SMAA_PRESET_HIGH or SMAA_PRESET_ULTRA) and SMAA_STAGE_VS for the vertex
// shaders, then includes this file. The vertex shaders draw one triangle over the whole image (no vertex buffer):
// Vulkan's top-left texture origin is Direct3D's, which the reference and its AreaTex / SearchTex tables assume.
//
// Bindings (vk_smaa.c bind): edge 0 the picture through a non-sRGB view (luma edges on gamma-encoded values, as the
// reference requires); blend 0 the edges, 1 AreaTex, 2 SearchTex; neighbour 0 the picture through its own (sRGB)
// view, so the blend is done in linear light and the sRGB attachment encodes it again, 1 the blend weights.
#extension GL_GOOGLE_include_directive : require

layout(push_constant) uniform SmaaParams {
    vec4 metrics;   // 1 / width, 1 / height, width, height of the picture's image
} pc;

#define SMAA_GLSL_4 1
#define SMAA_RT_METRICS pc.metrics
#ifdef SMAA_STAGE_VS
#define SMAA_INCLUDE_PS 0
#else
#define SMAA_INCLUDE_VS 0
#endif
#include "smaa/SMAA.hlsl"

#ifdef SMAA_STAGE_VS
layout(location = 0) out vec2 v_uv;
#if defined(SMAA_PASS_EDGE)
layout(location = 1) out vec4 v_offset[3];
#elif defined(SMAA_PASS_BLEND)
layout(location = 1) out vec2 v_pixcoord;
layout(location = 2) out vec4 v_offset[3];
#else
layout(location = 1) out vec4 v_offset;
#endif

void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);   // (0,0) (2,0) (0,2): covers the image
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
#if defined(SMAA_PASS_EDGE)
    SMAAEdgeDetectionVS(v_uv, v_offset);
#elif defined(SMAA_PASS_BLEND)
    SMAABlendingWeightCalculationVS(v_uv, v_pixcoord, v_offset);
#else
    SMAANeighborhoodBlendingVS(v_uv, v_offset);
#endif
}

#else   // fragment shaders
layout(location = 0) in vec2 v_uv;
#if defined(SMAA_PASS_EDGE)
layout(location = 1) in vec4 v_offset[3];
layout(set = 0, binding = 0) uniform sampler2D colorTexGamma;
layout(location = 0) out vec2 o_edges;
void main() { o_edges = SMAALumaEdgeDetectionPS(v_uv, v_offset, colorTexGamma); }
#elif defined(SMAA_PASS_BLEND)
layout(location = 1) in vec2 v_pixcoord;
layout(location = 2) in vec4 v_offset[3];
layout(set = 0, binding = 0) uniform sampler2D edgesTex;
layout(set = 0, binding = 1) uniform sampler2D areaTex;
layout(set = 0, binding = 2) uniform sampler2D searchTex;
layout(location = 0) out vec4 o_weights;
void main() { o_weights = SMAABlendingWeightCalculationPS(v_uv, v_pixcoord, v_offset, edgesTex, areaTex, searchTex, vec4(0.0)); }
#else
layout(location = 1) in vec4 v_offset;
layout(set = 0, binding = 0) uniform sampler2D colorTex;
layout(set = 0, binding = 1) uniform sampler2D blendTex;
layout(location = 0) out vec4 o_color;
void main() { o_color = SMAANeighborhoodBlendingPS(v_uv, v_offset, colorTex, blendTex); }
#endif
#endif
