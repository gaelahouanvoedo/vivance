#version 450
// Interface RmlUi : sommets en pixels, transformés par projection * transformation de l'élément.
layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec4 inColor;  // prémultiplié, sRGB
layout(location = 2) in vec2 inUv;

layout(set = 0, binding = 0) uniform Draw {
    mat4 transform;
    vec4 translationMode;  // xy : translation, z : mode (0 texture, 1 dégradé), w : nombre d'arrêts
    vec4 gradientPV;       // xy : point de départ / centre, zw : vecteur / courbure
    vec4 stopColors[16];
    vec4 stopPositions[4];
    ivec4 gradientFunction;
} draw;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outUv;

void main() {
    outColor = inColor;
    outUv = inUv;
    gl_Position = draw.transform * vec4(inPosition + draw.translationMode.xy, 0.0, 1.0);
}
