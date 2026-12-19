// SMAA luma edge detection, Ultra preset (threshold 0.05) (runtime/shaders/smaa_pass.glsl says how the passes fit together).
#version 450
#define SMAA_PASS_EDGE
#define SMAA_PRESET_ULTRA
#include "smaa_pass.glsl"
