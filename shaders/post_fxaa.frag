#version 450
// Anti-crénelage FXAA (d'après Timothy Lottes) : repère les bords par le contraste de luminance (alpha de l'image
// composée) et lisse le long de leur direction ; les bords des feuilles et les fils ne scintillent plus.
// Entrée encodée gamma ; sortie linéaire (l'écran sRGB réencode).
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D image;

layout(push_constant) uniform Push {
    vec4 texel;  // xy : taille d'un pixel
} pc;

const float kReduceMin = 1.0 / 128.0;
const float kReduceMul = 1.0 / 8.0;
const float kSpanMax = 8.0;

void main() {
    vec2 t = pc.texel.xy;
    if (pc.texel.z > 0.5) {
        // Anti-crénelage temporel déjà fait : il adoucit l'image ; on lui rend sa netteté (renforcement adaptatif au
        // contraste, inspiré de CAS : fort sur les zones douces, retenu sur les bords déjà marqués, sans halo).
        vec3 c = texture(image, uv).rgb;
        vec3 n = texture(image, uv + vec2(0.0, -t.y)).rgb;
        vec3 s = texture(image, uv + vec2(0.0, t.y)).rgb;
        vec3 e = texture(image, uv + vec2(t.x, 0.0)).rgb;
        vec3 w = texture(image, uv + vec2(-t.x, 0.0)).rgb;
        vec3 lo = min(c, min(min(n, s), min(e, w)));
        vec3 hi = max(c, max(max(n, s), max(e, w)));
        vec3 amp = sqrt(clamp(min(lo, 1.0 - hi) / max(hi, vec3(1e-4)), 0.0, 1.0));
        vec3 k = amp * (-1.0 / 5.6);  // netteté ~0,7
        vec3 sharp = clamp((c + (n + s + e + w) * k) / (1.0 + 4.0 * k), 0.0, 1.0);
        outColor = vec4(pow(sharp, vec3(2.2)), 1.0);
        return;
    }
    float lumaNW = texture(image, uv + vec2(-1.0, -1.0) * t).a;
    float lumaNE = texture(image, uv + vec2(1.0, -1.0) * t).a;
    float lumaSW = texture(image, uv + vec2(-1.0, 1.0) * t).a;
    float lumaSE = texture(image, uv + vec2(1.0, 1.0) * t).a;
    vec4 center = texture(image, uv);
    float lumaM = center.a;
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)), (lumaNW + lumaSW) - (lumaNE + lumaSE));
    float reduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.25 * kReduceMul, kReduceMin);
    float rcpMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcpMin, vec2(-kSpanMax), vec2(kSpanMax)) * t;

    vec3 a = 0.5 * (texture(image, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(image, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(image, uv + dir * -0.5).rgb + texture(image, uv + dir * 0.5).rgb);
    float lumaB = dot(b, vec3(0.299, 0.587, 0.114));
    vec3 result = (lumaB < lumaMin || lumaB > lumaMax) ? a : b;
    if (lumaMax - lumaMin < 0.04) result = center.rgb;  // zone sans bord : image nette, telle quelle
    outColor = vec4(pow(result, vec3(2.2)), 1.0);
}
