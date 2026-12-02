#version 450
// Décor : géométrie à couleur par sommet (ombrage déjà dans les couleurs). Décor « éclairé » (params.x) : murs, sols,
// terrain suivent la lumière du jour et reçoivent celle des lampes ; sinon couleur telle quelle (halos, écrans).
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inColor;  // linéaire, alpha non prémultiplié

layout(set = 0, binding = 0) uniform Scene {
    mat4 viewProj;
    vec4 cameraPosition;
    vec4 keyDirection;
    vec4 keyColor;
    vec4 fillDirection;
    vec4 fillColor;
    vec4 ambient;
    vec4 rimColor;
    vec4 decorLight;
    vec4 lightCount;
    vec4 lightPosition[16];
    vec4 lightColor[16];
} scene;

layout(push_constant) uniform Push {
    mat4 model;
    vec4 tint;
    vec4 params;
} pc;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec3 outWorldPosition;  // détail procédural des sols (color.frag)

void main() {
    vec4 world = pc.model * vec4(inPosition, 1.0);
    outColor = inColor * pc.tint;  // éclairage du décor « éclairé » : au pixel (color.frag)
    outWorldPosition = world.xyz;
    gl_Position = scene.viewProj * world;
}
