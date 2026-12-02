#version 450
// Halo lumineux, réduction : moyenne pondérée de 13 échantillons (filtre sans scintillement), moitié de taille.
// Sans seuil : la plus petite réduction donne aussi la luminosité moyenne de l'image (exposition).
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D source;

layout(push_constant) uniform Push {
    vec4 texel;  // xy : taille d'un pixel de la source
} pc;

void main() {
    vec2 t = pc.texel.xy;
    vec3 a = texture(source, uv + t * vec2(-2.0, -2.0)).rgb;
    vec3 b = texture(source, uv + t * vec2(0.0, -2.0)).rgb;
    vec3 c = texture(source, uv + t * vec2(2.0, -2.0)).rgb;
    vec3 d = texture(source, uv + t * vec2(-2.0, 0.0)).rgb;
    vec3 e = texture(source, uv).rgb;
    vec3 f = texture(source, uv + t * vec2(2.0, 0.0)).rgb;
    vec3 g = texture(source, uv + t * vec2(-2.0, 2.0)).rgb;
    vec3 h = texture(source, uv + t * vec2(0.0, 2.0)).rgb;
    vec3 i = texture(source, uv + t * vec2(2.0, 2.0)).rgb;
    vec3 j = texture(source, uv + t * vec2(-1.0, -1.0)).rgb;
    vec3 k = texture(source, uv + t * vec2(1.0, -1.0)).rgb;
    vec3 l = texture(source, uv + t * vec2(-1.0, 1.0)).rgb;
    vec3 m = texture(source, uv + t * vec2(1.0, 1.0)).rgb;
    vec3 color = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    outColor = vec4(min(color, vec3(64.0)), 1.0);  // garde-fou contre une valeur aberrante
}
