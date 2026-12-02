#version 450
// Personnages : déformation par le squelette (skinning) sur le GPU, 4 os par sommet.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in uvec4 inJoints;
layout(location = 4) in vec4 inWeights;

layout(set = 0, binding = 0) uniform Scene {
    mat4 viewProj;
    vec4 cameraPosition;
    vec4 keyDirection;  // direction vers laquelle la lumière se propage
    vec4 keyColor;
    vec4 fillDirection;
    vec4 fillColor;
    vec4 ambient;
    vec4 rimColor;
    vec4 decorLight;
    vec4 lightCount;  // y : horloge du décor animé (s)
} scene;

layout(std430, set = 1, binding = 0) readonly buffer Joints {
    mat4 joints[];
};
// Formes (morph targets) en demi-précision : deltas[forme * sommetsDesFormes + sommet] = (x y | z 0), poids par forme.
layout(std430, set = 1, binding = 1) readonly buffer MorphDeltas {
    uvec2 deltas[];
};
layout(std430, set = 1, binding = 2) readonly buffer MorphWeights {
    float weights[];
};

layout(push_constant) uniform Push {
    mat4 model;
    vec4 baseColor;
    vec4 params;  // x : seuil alpha (0 = aucun), y : 1 si animé par le squelette,
                  // z : nombre de formes, w : nombre total de sommets du modèle
    vec4 surface; // x : 1 = feuillage de la végétation, y : amplitude du vent (m) ou, hors feuillage, avance de la
                  // couche d'un vêtement (m), z : genre d'eau, w : profondeur
    vec4 glow;     // w : décalage du sommet dans les formes (couches de volume des cheveux : formes partagées)
} pc;

layout(location = 0) out vec3 outWorldPosition;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUv;

// Capsules du corps (vêtements, SkinnedModel::setBodyCapsules) : en fin du tampon des os, un en-tête (nombre de
// capsules) précédé de 4 emplacements : [0] = début du segment (xyz) et rayon où repousser (w), [1] = fin du segment
// (xyz), [2] et [3] = rangs des os épargnés (-1 : aucun). Un sommet qui suit ces os (jambe, manche) n'est pas repoussé.
vec3 pushOutOfBody(vec3 p) {
    int n = joints.length();
    int count = int(joints[n - 1][0][0] + 0.5);
    for (int k = 0; k < count; ++k) {
        mat4 c = joints[n - 5 + k];
        vec3 a = c[0].xyz, b = c[1].xyz;
        float r = c[0].w;
        // Os épargnés (jambes, bras) : un sommet qui les suit (jambe du pantalon, manche) n'est pas repoussé.
        float follow = 0.0;
        for (int s = 0; s < 8; ++s) {
            float b = s < 4 ? c[2][s] : c[3][s - 4];
            if (b < -0.5) continue;
            uint bone = uint(floor(b + 0.5));
            follow += inJoints.x == bone ? inWeights.x : 0.0;
            follow += inJoints.y == bone ? inWeights.y : 0.0;
            follow += inJoints.z == bone ? inWeights.z : 0.0;
            follow += inJoints.w == bone ? inWeights.w : 0.0;
        }
        if (follow > 0.2) continue;
        vec3 ab = b - a;
        float t = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
        vec3 q = a + ab * t;
        vec3 d = p - q;
        float dist = length(d);
        if (dist < r && dist > 1e-5) p = q + d / dist * r;
    }
    return p;
}

void main() {
    vec3 position = inPosition;
    int morphCount = int(pc.params.z);
    int vertexCount = int(pc.params.w);
    int morphShift = int(pc.glow.w);
    for (int m = 0; m < morphCount; ++m) {
        float w = weights[m];
        if (w != 0.0) {
            uvec2 d = deltas[m * vertexCount + gl_VertexIndex + morphShift];
            position += w * vec3(unpackHalf2x16(d.x), unpackHalf2x16(d.y).x);
        }
    }

    mat4 skin = mat4(1.0);
    if (pc.params.y > 0.5) {
        skin = inWeights.x * joints[inJoints.x] + inWeights.y * joints[inJoints.y] +
               inWeights.z * joints[inJoints.z] + inWeights.w * joints[inJoints.w];
    }
    mat4 world = pc.model * skin;
    vec4 worldPosition = pc.model * vec4(pc.params.y > 0.5 ? pushOutOfBody((skin * vec4(position, 1.0)).xyz)
                                                        : position, 1.0);  // vêtement : hors des jambes
    if (pc.surface.x > 1.5) {
        // Linge étendu : il ondule au vent, de plus en plus vers le bas (accroché au fil, vers 1,95 m).
        float t = scene.lightCount.y;
        float phase = dot(worldPosition.xz, vec2(0.9, 0.7));
        float hang = clamp((1.95 - worldPosition.y) / 0.9, 0.0, 1.0);
        float gust = sin(t * 2.2 + phase) + 0.5 * sin(t * 5.1 + phase * 2.3);
        worldPosition.xz += vec2(0.6, 0.8) * gust * pc.surface.y * hang * hang;
    } else if (pc.surface.x > 0.5) {
        // Vent : les feuillages se balancent doucement, plus en hauteur qu'au ras du sol ; la phase varie avec la
        // position (les arbres ne bougent pas tous ensemble), deux fréquences pour un mouvement naturel.
        float t = scene.lightCount.y;
        float phase = dot(worldPosition.xz, vec2(0.31, 0.23));
        float gust = sin(t * 1.3 + phase) + 0.45 * sin(t * 2.9 + phase * 1.7 + worldPosition.y);
        float reach = pc.surface.y * (0.35 + 0.12 * clamp(worldPosition.y, 0.0, 10.0));
        worldPosition.xz += vec2(0.8, 0.6) * gust * reach;
        worldPosition.y += 0.25 * reach * sin(t * 2.1 + phase * 2.3);
    }
    outWorldPosition = worldPosition.xyz;
    outNormal = mat3(world) * inNormal;
    outUv = inUv;
    if (pc.surface.x < 0.5 && pc.surface.y > 0.0) {
        // Couche de vêtement : avancée le long du regard (même place à l'écran, éclairage inchangé), la couche du
        // dessus l'emporte là où deux pièces se traversent de quelques millimètres.
        vec3 toCamera = scene.cameraPosition.xyz - worldPosition.xyz;
        float distanceToCamera = length(toCamera);
        worldPosition.xyz += toCamera / max(distanceToCamera, 1e-4) * min(pc.surface.y, distanceToCamera * 0.25);
    }
    gl_Position = scene.viewProj * worldPosition;
}
