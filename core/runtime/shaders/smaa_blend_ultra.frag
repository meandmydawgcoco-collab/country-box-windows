// SMAA blending weights, Ultra preset (32 search steps, 16 diagonal, corner rounding 25) (runtime/shaders/smaa_pass.glsl says how the passes fit together).
#version 450
#define SMAA_PASS_BLEND
#define SMAA_PRESET_ULTRA
#include "smaa_pass.glsl"
