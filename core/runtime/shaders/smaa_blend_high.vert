// SMAA blending weights, vertex shader, High preset (16 search steps) (runtime/shaders/smaa_pass.glsl says how the passes fit together).
#version 450
#define SMAA_PASS_BLEND
#define SMAA_PRESET_HIGH
#define SMAA_STAGE_VS
#include "smaa_pass.glsl"
