#version 450
// Mosaïque de pudeur : chaque bloc de N x N pixels prend la couleur de la scène en son centre (gros pixels qui
// suivent l'image réelle, comme dans les jeux de simulation de vie). Blocs alignés sur l'écran : ils ne
// « glissent » pas quand le personnage bouge un peu.
layout(push_constant) uniform Constants {
    vec4 rect;
    vec4 params;  // largeur, hauteur (pixels), taille des blocs (pixels)
} pc;
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(location = 0) out vec4 outColor;

void main() {
    const float block = pc.params.z;
    const vec2 center = (floor(gl_FragCoord.xy / block) + 0.5) * block;
    outColor = vec4(texture(scene, center / pc.params.xy).rgb, 1.0);
}
