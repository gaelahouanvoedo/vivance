#version 450
// Occlusion ambiante (demi-résolution) : depuis la profondeur de la scène, la part du ciel que voit chaque point
// (coins, pied des murs, dessous des meubles, entre les feuilles). Échantillons dans l'hémisphère autour de la
// normale reconstruite, tournés au hasard d'un pixel à l'autre (bruit lissé à la composition).
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outAo;

layout(set = 0, binding = 0) uniform sampler2D depthTex;

layout(push_constant) uniform Push {
    vec4 proj;    // x : projection[0][0], y : projection[1][1], z : plan proche, w : plan lointain
    vec4 params;  // x : rayon (m), y : force, zw : taille d'un pixel de la profondeur
    vec4 extra;   // x : grossissement maximal du rayon au loin
    vec4 sun;     // xyz : direction vers le soleil (repère de la caméra), w : force des ombres de contact
} pc;

float linearDepth(float d) {
    return pc.proj.z * pc.proj.w / (pc.proj.w - d * (pc.proj.w - pc.proj.z));
}

vec3 viewPosition(vec2 at) {
    float z = linearDepth(texture(depthTex, at).r);
    vec2 ndc = at * 2.0 - 1.0;
    return vec3(ndc.x * z / pc.proj.x, ndc.y * z / pc.proj.y, -z);
}

vec2 project(vec3 p) {
    vec2 ndc = vec2(pc.proj.x * p.x, pc.proj.y * p.y) / -p.z;
    return ndc * 0.5 + 0.5;
}

void main() {
    float d = texture(depthTex, uv).r;
    if (d >= 0.99999 || pc.params.y <= 0.0) {
        outAo = vec4(1.0);
        return;
    }
    vec3 p = viewPosition(uv);
    vec2 texel = pc.params.zw;
    vec3 px = viewPosition(uv + vec2(texel.x, 0.0)) - p;
    vec3 py = viewPosition(uv + vec2(0.0, texel.y)) - p;
    vec3 n = normalize(cross(px, py));
    if (dot(n, -p) < 0.0) n = -n;
    // Repère tourné au hasard (bruit à gradient entrelacé : régulier, se lisse bien).
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float angle = noise * 6.2831853;
    vec3 helper = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(helper, n));
    vec3 b = cross(n, t);
    vec3 tr = t * cos(angle) + b * sin(angle);
    vec3 br = cross(n, tr);
    float radius = pc.params.x * clamp(-p.z / 6.0, 0.35, max(pc.extra.x, 0.35));  // plus large au loin (ville vue de haut)
    // Contre l'auto-occlusion des grandes surfaces planes (murs vus de loin ou en biais : la précision de la profondeur
    // baisse avec la distance et les échantillons rasants passaient « derrière » le mur, en bandes verticales) : départ
    // décalé le long de la normale, marge qui grandit avec la distance.
    float depth = -p.z;
    p += n * (0.04 * radius + 0.002 * depth);
    float bias = 0.03 * radius + 0.004 * depth;
    const int kSamples = 12;
    float occlusion = 0.0;
    for (int i = 0; i < kSamples; ++i) {
        float k = (float(i) + 0.5) / float(kSamples);
        float a = float(i) * 2.39996;
        float r = sqrt(k);
        vec3 dir = tr * (cos(a) * r) + br * (sin(a) * r) + n * sqrt(1.0 - k);
        float scale = mix(0.15, 1.0, k * k);
        vec3 s = p + dir * radius * scale;
        vec2 at = project(s);
        if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) continue;
        float sceneZ = linearDepth(texture(depthTex, at).r);
        float sampleZ = -s.z;
        float range = smoothstep(0.0, 1.0, radius / max(abs(-p.z - sceneZ), 1e-3));
        occlusion += (sceneZ < sampleZ - bias ? 1.0 : 0.0) * range;
    }
    float ao = 1.0 - pc.params.y * occlusion / float(kSamples);
    // Ombres de contact : court rayon vers le soleil (30 cm à 6 m de la caméra) dans la profondeur de l'écran ; un objet
    // juste devant (moins de 40 cm d'épaisseur) cache le soleil : pieds au sol, pieds de meubles, objets posés.
    float contact = 1.0;
    if (pc.sun.w > 0.0 && dot(n, pc.sun.xyz) > 0.05) {
        float len = 0.3 * clamp(depth / 6.0, 0.5, 2.0);
        const int kSteps = 10;
        float shadow = 0.0;
        for (int i = 0; i < kSteps; ++i) {
            float t = len * (float(i) + 0.5 + noise * 0.5) / float(kSteps);
            vec3 s = p + pc.sun.xyz * t;
            vec2 at = project(s);
            if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) break;
            float dz = -s.z - linearDepth(texture(depthTex, at).r);
            if (dz > 0.015 + 0.003 * depth && dz < 0.4) {
                shadow = 1.0 - 0.6 * t / len;   // plus franche tout près du contact
                break;
            }
        }
        contact = 1.0 - pc.sun.w * shadow;
    }
    outAo = vec4(clamp(ao * contact, 0.0, 1.0));
}
