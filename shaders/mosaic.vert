#version 450
// Mosaïque de pudeur : un rectangle de l'écran (pixels), sans tampon de sommets (deux triangles).
layout(push_constant) uniform Constants {
    vec4 rect;    // x0, y0, x1, y1 en pixels
    vec4 params;  // largeur et hauteur de l'écran (pixels), taille des blocs (pixels), inutilisé
} pc;

void main() {
    const vec2 corners[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));
    const vec2 c = corners[gl_VertexIndex];
    const vec2 pixel = mix(pc.rect.xy, pc.rect.zw, c);
    gl_Position = vec4(pixel / pc.params.xy * 2.0 - 1.0, 0.0, 1.0);
}
