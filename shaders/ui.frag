#version 450
// Interface RmlUi : couleurs prémultipliées sRGB, converties en linéaire pour le framebuffer sRGB.
layout(location = 0) in vec4 inColor;
layout(location = 1) in vec2 inUv;

layout(set = 0, binding = 0) uniform Draw {
    mat4 transform;
    vec4 translationMode;
    vec4 gradientPV;
    vec4 stopColors[16];
    vec4 stopPositions[4];
    ivec4 gradientFunction;  // x : 0 linéaire, 1 radial, 2 conique ; y : 1 si répété
} draw;

layout(set = 1, binding = 0) uniform sampler2D uTexture;
layout(location = 0) out vec4 outColor;

const float PI = 3.14159265;

float stopPosition(int i) {
    return draw.stopPositions[i / 4][i % 4];
}

vec4 gradient(vec2 p) {
    vec2 origin = draw.gradientPV.xy;
    vec2 v = draw.gradientPV.zw;
    float t = 0.0;
    if (draw.gradientFunction.x == 0) {
        t = dot(v, p - origin) / dot(v, v);
    } else if (draw.gradientFunction.x == 1) {
        t = length(v * (p - origin));
    } else {
        mat2 r = mat2(v.x, -v.y, v.y, v.x);
        vec2 d = r * (p - origin);
        t = 0.5 + atan(-d.x, d.y) / (2.0 * PI);
    }
    int count = int(draw.translationMode.w);
    if (draw.gradientFunction.y == 1) {
        float t0 = stopPosition(0);
        float t1 = stopPosition(count - 1);
        t = t0 + mod(t - t0, t1 - t0);
    }
    vec4 color = draw.stopColors[0];
    for (int i = 1; i < count; ++i) {
        color = mix(color, draw.stopColors[i], smoothstep(stopPosition(i - 1), stopPosition(i), t));
    }
    return color;
}

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}

void main() {
    vec4 color = draw.translationMode.z > 0.5 ? gradient(inUv) * inColor : texture(uTexture, inUv) * inColor;
    if (color.a > 0.0) {
        color.rgb = srgbToLinear(color.rgb / color.a) * color.a;
    }
    outColor = color;
}
