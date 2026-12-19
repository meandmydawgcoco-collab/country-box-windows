// SMAA luma edge detection, High preset (threshold 0.1) (runtime/shaders/smaa_pass.glsl says how the passes fit together).
#version 450
#define SMAA_PASS_EDGE
#define SMAA_PRESET_HIGH
#include "smaa_pass.glsl"
