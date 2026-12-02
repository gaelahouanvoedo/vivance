#version 450
// Anti-crénelage temporel : chaque image est rendue avec la caméra décalée d'une fraction de pixel ; on la mélange à
// l'image cumulée des précédentes, recalée selon le mouvement de la caméra (profondeur + matrices). L'historique est
// borné par les couleurs voisines de l'image actuelle (espace YCoCg) : ce qui bouge (personnages, feuillages) ne
// laisse pas de traînée. Résultat : bords nets et stables, sans scintillement des feuilles et des fils.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D scene;
layout(set = 0, binding = 1) uniform sampler2D history;
layout(set = 0, binding = 2) uniform sampler2D depthTex;

layout(push_constant) uniform Push {
    vec4 params;  // xy : taille d'un pixel, z : part de l'historique, w : 1 = pas d'historique (nouvelle vue)
    vec4 b;
    vec4 c;
    vec4 d;
    mat4 reproject;  // écran courant -> écran précédent
} pc;

vec3 toYCoCg(vec3 c) {
    return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b);
}

vec3 fromYCoCg(vec3 c) {
    return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

// Lecture de l'historique en Catmull-Rom (9 lectures bilinéaires) : contrairement à la lecture bilinéaire simple,
// elle ne lisse pas l'image à chaque reprojection (sinon le flou s'accumule d'image en image).
vec3 sampleHistory(vec2 at) {
    vec2 size = 1.0 / pc.params.xy;
    vec2 pos = at * size;
    vec2 center = floor(pos - 0.5) + 0.5;
    vec2 f = pos - center;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 t0 = (center - 1.0) * pc.params.xy;
    vec2 t3 = (center + 2.0) * pc.params.xy;
    vec2 t12 = (center + w2 / w12) * pc.params.xy;
    vec3 sum = vec3(0.0);
    sum += texture(history, vec2(t0.x, t0.y)).rgb * (w0.x * w0.y);
    sum += texture(history, vec2(t12.x, t0.y)).rgb * (w12.x * w0.y);
    sum += texture(history, vec2(t3.x, t0.y)).rgb * (w3.x * w0.y);
    sum += texture(history, vec2(t0.x, t12.y)).rgb * (w0.x * w12.y);
    sum += texture(history, vec2(t12.x, t12.y)).rgb * (w12.x * w12.y);
    sum += texture(history, vec2(t3.x, t12.y)).rgb * (w3.x * w12.y);
    sum += texture(history, vec2(t0.x, t3.y)).rgb * (w0.x * w3.y);
    sum += texture(history, vec2(t12.x, t3.y)).rgb * (w12.x * w3.y);
    sum += texture(history, vec2(t3.x, t3.y)).rgb * (w3.x * w3.y);
    return max(sum, vec3(0.0));
}

void main() {
    vec3 current = texture(scene, uv).rgb;
    if (pc.params.w > 0.5) {
        outColor = vec4(current, 1.0);
        return;
    }
    // Voisinage 3 × 3 : moyenne et écart (boîte de couleurs admissibles pour l'historique).
    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec3 c = toYCoCg(texture(scene, uv + vec2(x, y) * pc.params.xy).rgb);
            m1 += c;
            m2 += c * c;
        }
    }
    m1 /= 9.0;
    vec3 sigma = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0.0)));
    vec3 lo = m1 - sigma;
    vec3 hi = m1 + sigma;

    float depth = texture(depthTex, uv).r;
    vec4 previous = pc.reproject * vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec2 puv = previous.xy / previous.w * 0.5 + 0.5;
    if (any(lessThan(puv, vec2(0.0))) || any(greaterThan(puv, vec2(1.0)))) {
        outColor = vec4(current, 1.0);
        return;
    }
    vec3 past = toYCoCg(sampleHistory(puv));
    past = fromYCoCg(clamp(past, lo, hi));
    // Mouvement rapide (grand décalage) : moins d'historique.
    float motion = length((puv - uv) / pc.params.xy);
    float keep = pc.params.z * mix(1.0, 0.75, clamp(motion / 12.0, 0.0, 1.0));
    outColor = vec4(mix(current, past, keep), 1.0);
}
