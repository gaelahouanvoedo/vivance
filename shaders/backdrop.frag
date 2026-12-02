#version 450
// Fond du studio AfriLife : ciel en dégradé, sol sombre, halo émeraude au pied du personnage.
// Couleurs linéaires (le framebuffer sRGB applique le gamma).
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform Backdrop {
    vec4 skyTop;
    vec4 skyMid;
    vec4 skyBottom;
    vec4 floorCenter;
    vec4 floorEdge;
    vec4 glow;
    vec4 params;  // x : horizon, y : ratio d'aspect, z : temps
} pc;

// Bruit de tramage : évite les bandes visibles dans les dégradés sombres.
float dither(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453) / 255.0 - 0.5 / 255.0;
}

void main() {
    float horizon = pc.params.x;
    float aspect = pc.params.y;
    vec3 color;

    if (uv.y < horizon) {
        float t = uv.y / horizon;
        color = t < 0.6 ? mix(pc.skyTop.rgb, pc.skyMid.rgb, t / 0.6)
                        : mix(pc.skyMid.rgb, pc.skyBottom.rgb, (t - 0.6) / 0.4);
    } else {
        vec2 p = vec2((uv.x - 0.5) * aspect, (uv.y - horizon) / (1.0 - horizon));
        float radial = clamp(length(vec2(p.x * 0.55, 1.0 - p.y)), 0.0, 1.0);
        color = mix(pc.floorCenter.rgb, pc.floorEdge.rgb, smoothstep(0.1, 1.0, radial));
        float pool = exp(-dot(vec2(p.x * 1.6, (p.y - 0.62) * 3.2), vec2(p.x * 1.6, (p.y - 0.62) * 3.2)));
        float pulse = 0.85 + 0.15 * sin(pc.params.z * 1.2);
        color += pc.glow.rgb * pool * 0.22 * pulse;
    }

    color += pc.glow.rgb * exp(-abs(uv.y - horizon) * 80.0) * 0.05;  // lueur de l'horizon
    vec2 v = uv - 0.5;
    color *= 1.0 - dot(v, v) * 0.55;                                // vignettage
    outColor = vec4(color + dither(gl_FragCoord.xy), 1.0);
}
