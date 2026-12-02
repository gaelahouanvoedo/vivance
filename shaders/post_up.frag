#version 450
// Halo lumineux, agrandissement : le niveau plus petit (filtre en tente, 9 échantillons) + ce niveau-ci, chacun
// filtré par un seuil doux (seules les zones lumineuses brillent : soleil, lampes, reflets, éclats).
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D smaller;
layout(set = 0, binding = 1) uniform sampler2D level;

layout(push_constant) uniform Push {
    vec4 params;  // xy : taille d'un pixel du niveau plus petit, z : seuil, w : 1 si « smaller » est une réduction brute
} pc;

vec3 knee(vec3 c) {
    float threshold = pc.params.z;
    float soft = threshold * 0.5;
    float bright = max(c.r, max(c.g, c.b));
    float rq = clamp(bright - threshold + soft, 0.0, 2.0 * soft);
    rq = rq * rq / (4.0 * soft + 1e-4);
    return c * max(rq, bright - threshold) / max(bright, 1e-4);
}

void main() {
    vec2 t = pc.params.xy;
    vec3 sum = texture(smaller, uv).rgb * 4.0;
    sum += (texture(smaller, uv + vec2(t.x, 0.0)).rgb + texture(smaller, uv - vec2(t.x, 0.0)).rgb +
            texture(smaller, uv + vec2(0.0, t.y)).rgb + texture(smaller, uv - vec2(0.0, t.y)).rgb) * 2.0;
    sum += texture(smaller, uv + t).rgb + texture(smaller, uv - t).rgb + texture(smaller, uv + vec2(t.x, -t.y)).rgb +
           texture(smaller, uv + vec2(-t.x, t.y)).rgb;
    vec3 up = sum / 16.0;
    if (pc.params.w > 0.5) up = knee(up);
    outColor = vec4(up + knee(texture(level, uv).rgb), 1.0);
}
