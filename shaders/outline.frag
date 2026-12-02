#version 450
// Couleur du trait de contour : brun très sombre et chaud plutôt que noir (rendu « illustration ») ; blanc pour
// l'objet visé par la souris (surlignage).
layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in float inHighlight;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = mix(vec4(0.11, 0.07, 0.09, 1.0), vec4(1.0, 1.0, 1.0, 1.0), inHighlight);
}
