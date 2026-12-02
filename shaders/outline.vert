#version 450
// Contour dessiné des personnages (coque inversée) : même déformation que mesh.vert,
// sommets poussés le long de la normale, faces avant éliminées par le pipeline.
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
    vec4 surface; // y (hors feuillage) : avance de la couche d'un vêtement (m), comme mesh.vert
    vec4 glow;     // w : décalage du sommet dans les formes (couches de volume des cheveux : formes partagées)
} pc;

layout(location = 0) out vec3 outWorldPosition;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUv;
layout(location = 3) out float outHighlight;  // 1 : objet visé (contour blanc, plus épais)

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
    const bool highlight = pc.params.x < -0.5;
    outHighlight = highlight ? 1.0 : 0.0;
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
    vec3 worldNormal = normalize(mat3(world) * inNormal);
    vec4 worldPosition = pc.model * vec4(pc.params.y > 0.5 ? pushOutOfBody((skin * vec4(position, 1.0)).xyz)
                                                        : position, 1.0);  // vêtement : hors des jambes
    // Épaisseur constante à l'écran : proportionnelle à la distance à la caméra.
    float distanceToCamera = length(scene.cameraPosition.xyz - worldPosition.xyz);
    worldPosition.xyz += worldNormal * distanceToCamera * (highlight ? 0.0028 : 0.0007);
    outWorldPosition = worldPosition.xyz;
    // Personnage survolé (corps + vêtements, coques superposées) : la coque blanche est reculée le long du regard
    // (même place à l'écran), derrière tout le personnage ; seule sa silhouette extérieure reste visible, jamais les
    // bords d'un vêtement ou le corps au travers de la veste.
    if (highlight && pc.params.y > 0.5) {
        vec3 away = normalize(worldPosition.xyz - scene.cameraPosition.xyz);
        worldPosition.xyz += away * max(0.45, distanceToCamera * 0.02);
    }
    if (!highlight && pc.surface.x < 0.5 && pc.surface.y > 0.0) {  // même couche que le vêtement (mesh.vert)
        vec3 toCamera = scene.cameraPosition.xyz - worldPosition.xyz;
        float d = length(toCamera);
        worldPosition.xyz += toCamera / max(d, 1e-4) * min(pc.surface.y, d * 0.25);
    }
    outNormal = mat3(world) * inNormal;
    outUv = inUv;
    gl_Position = scene.viewProj * worldPosition;
}
