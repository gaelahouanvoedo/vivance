#version 450
// Carte d'ombre (modèles) : profondeur seule ; les feuillages et matériaux découpés gardent leur découpe (l'ombre
// d'un arbre montre ses feuilles, pas des rectangles).
layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(set = 2, binding = 0) uniform sampler2D baseColorTexture;

layout(push_constant) uniform Push {
    mat4 model;
    vec4 baseColor;
    vec4 params;  // x : seuil alpha (0 = opaque)
    vec4 surface;
} pc;

void main() {
    if (pc.params.x > 0.0 && texture(baseColorTexture, inUv).a * pc.baseColor.a < pc.params.x) {
        discard;
    }
}
