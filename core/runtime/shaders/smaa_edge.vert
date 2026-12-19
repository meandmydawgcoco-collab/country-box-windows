// SMAA edge detection, vertex shader (runtime/shaders/smaa_pass.glsl says how the passes fit together).
#version 450
#define SMAA_PASS_EDGE
#define SMAA_STAGE_VS
#include "smaa_pass.glsl"
