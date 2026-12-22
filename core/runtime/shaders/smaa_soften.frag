#version 450
// Country-Box Windows: the last pass of SMAA Max (runtime/vk_smaa.c), after SMAA Ultra. SMAA smooths the steps of long
// edges and leaves details about a pixel wide alone, such as the ragged outline of leaves and grass (cut-out textures).
// Here a pixel that stands out from its 3x3 neighbourhood is blended with the neighbour across its strongest edge; how
// far it stands out, against the contrast around it, is how much. A flat area, a soft gradient and a straight edge stay.
// Luma is read gamma-encoded (picGamma), the blend is done on the picture's own view (pic: linear light when sRGB).
layout(push_constant) uniform SoftenParams {
    vec4 metrics;
    ivec4 crop;   // the picture in its image: first x, y and last x, y
} pc;
layout(set = 0, binding = 0) uniform sampler2D picGamma;
layout(set = 0, binding = 1) uniform sampler2D pic;
layout(location = 0) out vec4 o_color;

const float MIN_CONTRAST = 0.0625, REL_CONTRAST = 0.125;

ivec2 at(ivec2 p) { return clamp(p, pc.crop.xy, pc.crop.zw); }
float luma(ivec2 p) { return dot(texelFetch(picGamma, at(p), 0).rgb, vec3(0.2126, 0.7152, 0.0722)); }

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 here = texelFetch(pic, p, 0);
    o_color = here;
    if (p != at(p)) return;
    float m = luma(p), n = luma(p + ivec2(0, -1)), s = luma(p + ivec2(0, 1)), w = luma(p + ivec2(-1, 0)),
          e = luma(p + ivec2(1, 0));
    float hi = max(m, max(max(n, s), max(w, e))), range = hi - min(m, min(min(n, s), min(w, e)));
    if (range <= max(MIN_CONTRAST, REL_CONTRAST * hi)) return;
    float nw = luma(p + ivec2(-1, -1)), ne = luma(p + ivec2(1, -1)), sw = luma(p + ivec2(-1, 1)),
          se = luma(p + ivec2(1, 1));
    float around = (2.0 * (n + s + w + e) + nw + ne + sw + se) / 12.0;
    float amount = smoothstep(0.0, 1.0, abs(around - m) / range);
    amount *= amount;
    // the edge runs across (its change is up-down) or down (left-right)?
    float across = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e);
    float down = abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * m) + abs(sw + se - 2.0 * s);
    ivec2 to = across >= down ? ivec2(0, abs(n - m) >= abs(s - m) ? -1 : 1) : ivec2(abs(w - m) >= abs(e - m) ? -1 : 1, 0);
    o_color = mix(here, texelFetch(pic, at(p + to), 0), amount);
}
