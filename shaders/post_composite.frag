#version 450
// Composition de l'image : scène HDR × occlusion ambiante (lissée en suivant la profondeur), options de flou (mouvement,
// profondeur de champ), exposition de base (aucun effet de couleur : choix du joueur). Sortie encodée gamma pour
// l'anti-crénelage ; la luminance va dans l'alpha.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D scene;
layout(set = 0, binding = 1) uniform sampler2D bloom;
layout(set = 0, binding = 2) uniform sampler2D aoTex;
layout(set = 0, binding = 3) uniform sampler2D depthTex;
layout(set = 0, binding = 4) uniform sampler2D average;

layout(push_constant) uniform Push {
    vec4 params;  // x : intensité du halo, y : exposition, z : 1 = exposition automatique, w : 1 = occlusion
    vec4 frame;   // xy : taille d'un pixel de l'occlusion, z : plan proche, w : plan lointain
    vec4 dof;     // x : distance nette (m), y : étendue nette (m), z : force du flou (0 : aucun),
                  // w : flou de mouvement (0 : aucun ; 1 : obturateur ouvert une demi-image)
    vec4 reserved;   // libre (garde la matrice à sa place dans les constantes communes de PostPass)
    mat4 reproject;  // écran courant -> écran de l'image précédente (mouvement de la caméra)
} pc;

// Flou de mouvement de la caméra : chaque pixel retrouve où il était à l'image précédente (profondeur + matrices) et
// l'image est moyennée le long de ce chemin. Limité à 4 % de l'écran (un saut de caméra ne barbouille pas tout) ;
// sous un demi-pixel de déplacement, l'image reste intacte.
vec3 motionBlur(vec3 color) {
    float depth = texture(depthTex, uv).r;
    vec4 previous = pc.reproject * vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec2 velocity = (uv - (previous.xy / previous.w * 0.5 + 0.5)) * pc.dof.w;
    float len = length(velocity);
    if (len > 0.04) velocity *= 0.04 / len;
    vec2 pixel = pc.frame.xy * 0.5;  // taille d'un pixel de l'image (l'occlusion est en demi-résolution)
    if (length(velocity / pixel) < 0.5) return color;
    const int kTaps = 10;
    vec3 sum = color;
    for (int i = 1; i < kTaps; ++i) {
        float t = float(i) / float(kTaps - 1) - 0.5;
        sum += texture(scene, clamp(uv + velocity * t, vec2(0.0), vec2(1.0))).rgb;
    }
    return sum / float(kTaps);
}

vec3 pbrNeutral(vec3 color) {
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;
    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression) return color;
    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;
    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(color, vec3(newPeak), g);
}

float linearDepth(float d) {
    return pc.frame.z * pc.frame.w / (pc.frame.w - d * (pc.frame.w - pc.frame.z));
}

// Flou de profondeur de champ : moyenne de 8 échantillons en disque, rayon selon le flou voulu.
vec3 blurAt(vec2 at, float amount) {
    vec2 texel = pc.frame.xy * 0.5;  // taille d'un pixel de l'image (l'occlusion est en demi-résolution)
    vec3 sum = texture(scene, at).rgb;
    float radius = 10.0 * amount;
    for (int i = 0; i < 12; ++i) {
        float a = float(i) * 2.39996;
        float r = sqrt((float(i) + 0.5) / 12.0) * radius;
        sum += texture(scene, at + vec2(cos(a), sin(a)) * r * texel).rgb;
    }
    return sum / 13.0;
}

void main() {
    vec3 color = texture(scene, uv).rgb;
    if (pc.dof.w > 0.0) color = motionBlur(color);
    // Profondeur de champ (créateur, menu) : loin du plan net, l'image se fond dans ses réductions (déjà floues).
    if (pc.dof.z > 0.0) {
        float z = linearDepth(texture(depthTex, uv).r);
        float coc = clamp((abs(z - pc.dof.x) - pc.dof.y) / max(pc.dof.y * 2.0, 0.01), 0.0, 1.0) * pc.dof.z;
        color = mix(color, blurAt(uv, coc), coc);
    }
    if (pc.params.w > 0.5) {
        float d0 = linearDepth(texture(depthTex, uv).r);
        float sum = 0.0;
        float weight = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                vec2 at = uv + vec2(x, y) * pc.frame.xy;
                float dz = abs(linearDepth(texture(depthTex, at).r) - d0) / max(d0, 1e-3);
                float w = exp(-dz * 40.0);
                sum += texture(aoTex, at).r * w;
                weight += w;
            }
        }
        color *= sum / max(weight, 1e-4);
    }
    // Exposition de base puis compression neutre des hautes lumières (Khronos PBR Neutral) : les couleurs restent
    // celles de la scène (ni saturation ni étalonnage : choix du joueur) ; seules les zones trop claires sont ramenées
    // en douceur au lieu d'être écrêtées en blanc. Ni halo, ni vignettage.
    color = pbrNeutral(max(color * pc.params.y, vec3(0.0)));
    vec3 encoded = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));    outColor = vec4(encoded, dot(encoded, vec3(0.299, 0.587, 0.114)));
}
