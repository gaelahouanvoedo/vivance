// Ombres portées en cascade et brouillard de distance (inclus par mesh.frag et color.frag, après la déclaration de
// « scene » et de « shadowMap »).

// Part de lumière directe reçue en P (1 : en plein soleil, 0 : à l'ombre). N : normale (décalage contre l'acné).
float shadowAt(vec3 P, vec3 N) {
    float strength = scene.shadowSplits.w;
    if (strength <= 0.0) return 1.0;
    float dist = length(P - scene.cameraPosition.xyz);
    int c = dist < scene.shadowSplits.x ? 0 : dist < scene.shadowSplits.y ? 1 : dist < scene.shadowSplits.z ? 2 : 3;
    if (c > 2) return 1.0;
    float texel = c == 0 ? scene.shadowTexel.x : c == 1 ? scene.shadowTexel.y : scene.shadowTexel.z;
    // Décalage le long de la normale, plus fort quand la lumière rase la surface (murs de face au soleil couchant) : sans
    // lui, de fines rayures sombres apparaissaient sur les grands murs, le long des arêtes des triangles.
    float graze = 1.0 - abs(dot(N, -scene.keyDirection.xyz));
    vec4 lp = scene.shadowMatrix[c] * vec4(P + N * texel * (1.5 + 3.0 * graze), 1.0);
    vec3 ndc = lp.xyz / lp.w;
    vec2 uv = ndc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || ndc.z > 1.0) return 1.0;
    // Filtrage sur un disque de 16 points (Poisson), tourné au hasard à chaque pixel : pénombre douce sans escaliers ni
    // motif répété (la comparaison matérielle est déjà bilinéaire).
    const vec2 kDisk[16] = vec2[16](
        vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725), vec2(-0.09418410, -0.92938870),
        vec2(0.34495938, 0.29387760), vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464),
        vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379), vec2(0.44323325, -0.97511554),
        vec2(0.53742981, -0.47373420), vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
        vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590), vec2(0.19984126, 0.78641367),
        vec2(0.14383161, -0.14100790));
    vec2 step_ = vec2(1.0 / textureSize(shadowMap, 0).xy) * 1.8;
    float angle = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
    mat2 spin = mat2(cos(angle), sin(angle), -sin(angle), cos(angle));
    float sum = 0.0;
    for (int i = 0; i < 16; ++i) {
        sum += texture(shadowMap, vec4(uv + spin * kDisk[i] * step_, float(c), ndc.z));
    }
    float lit = sum / 16.0;
    // Fondu au bout de la dernière cascade (pas de limite visible au loin).
    if (c == 2) lit = mix(lit, 1.0, smoothstep(scene.shadowSplits.z * 0.8, scene.shadowSplits.z, dist));
    return mix(1.0, lit, strength);
}

// Ombre d'une lampe (la nuit) : la face de la carte (6 par lampe) est celle de l'axe principal de la direction.
float pointShadow(int k, vec3 P, vec3 N) {
    vec3 at = P + N * 0.03;
    vec3 d = at - scene.pointShadowLights[k].xyz;
    vec3 a = abs(d);
    int face = a.x >= a.y && a.x >= a.z ? (d.x > 0.0 ? 0 : 1) : a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5);
    int layer = k * 6 + face;
    vec4 lp = scene.pointShadowMatrix[layer] * vec4(at, 1.0);
    vec3 ndc = lp.xyz / lp.w;
    vec2 uv = ndc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || ndc.z > 1.0 || ndc.z < 0.0) return 1.0;
    vec2 step_ = vec2(1.0 / textureSize(pointShadowMap, 0).xy);
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            sum += texture(pointShadowMap, vec4(uv + vec2(x, y) * step_, float(layer), ndc.z));
        }
    }
    return sum / 9.0;
}

// Ombre de la lampe n° i de lightPosition, si elle fait partie des lampes qui projettent des ombres.
float lampShadow(int i, vec3 P, vec3 N) {
    for (int k = 0; k < 2; ++k) {
        if (int(scene.pointShadowLights[k].w) == i) return pointShadow(k, P, N);
    }
    return 1.0;
}

// Lumière du ciel (hémisphère) : teinte de l'ambiance selon l'orientation (ciel au-dessus, sol en dessous).
// Lumière du ciel reçue par une face de normale n (ciel et sol de l'heure, harmoniques sphériques calculées par
// Stage3D) : couleur reçue par une matière blanche. Rien (vec3(-1)) hors de la ville et du terrain (studio).
bool hasSkyIrradiance() {
    return scene.skyIrradiance[0].w > 0.5;
}
vec3 skyIrradiance(vec3 n) {
    vec3 c = scene.skyIrradiance[0].rgb * 0.282095
           + scene.skyIrradiance[1].rgb * 0.488603 * n.y
           + scene.skyIrradiance[2].rgb * 0.488603 * n.z
           + scene.skyIrradiance[3].rgb * 0.488603 * n.x
           + scene.skyIrradiance[4].rgb * 1.092548 * n.x * n.y
           + scene.skyIrradiance[5].rgb * 1.092548 * n.y * n.z
           + scene.skyIrradiance[6].rgb * 0.315392 * (3.0 * n.z * n.z - 1.0)
           + scene.skyIrradiance[7].rgb * 1.092548 * n.x * n.z
           + scene.skyIrradiance[8].rgb * 0.546274 * (n.x * n.x - n.y * n.y);
    return max(c, vec3(0.0));
}

vec3 hemisphereTint(vec3 n) {
    float strength = scene.skyLight.w;
    if (strength <= 0.0) return vec3(1.0);
    vec3 ground = scene.groundLight.rgb / max(dot(scene.groundLight.rgb, vec3(0.3333)), 0.05) * 0.72;
    vec3 hemi = mix(ground, scene.skyLight.rgb, n.y * 0.5 + 0.5);
    return mix(vec3(1.0), hemi, strength);
}

// Lumière indirecte orientée (côté à l'ombre) : le ciel est plus clair du côté du soleil, et dans une pièce la lumière
// entre surtout par les ouvertures de ce côté puis rebondit. Les faces tournées vers le soleil reçoivent donc plus de
// lumière d'ombre que celles qui lui tournent le dos : chaque mur a sa valeur selon son orientation (volume lisible)
// au lieu d'un aplat identique partout (rendu « dessin »). Facteur de 0,68 (dos au soleil) à 1,12 (face au soleil).
float shadeDirection(vec3 n) {
    vec2 sun = -scene.keyDirection.xz;
    float len = length(sun);
    sun = len > 1e-3 ? sun / len : vec2(0.0, 1.0);
    return 0.8 + 0.32 * dot(n.xz, sun) + 0.12 * n.y;
}

// Rebond du sol : sa couleur éclaire le dessous des objets et le bas des murs, surtout près du sol et en plein jour.
vec3 groundBounce(vec3 n, vec3 P) {
    if (scene.groundLight.w <= 0.0) return vec3(0.0);
    float facing = clamp(0.35 - n.y * 0.65, 0.0, 1.0);
    float near = exp(-max(P.y, 0.0) / scene.groundLight.w);
    float daylight = clamp(dot(scene.keyColor.rgb, vec3(0.3333)), 0.0, 1.0);
    return scene.groundLight.rgb * facing * near * daylight * 0.32;
}

// Brouillard de distance : la couleur de l'horizon gagne avec la distance (sensation d'espace), un peu moins en
// hauteur.
vec3 applyFog(vec3 color, vec3 P) {
    float density = scene.fog.w;
    if (density <= 0.0) return color;
    float dist = length(P - scene.cameraPosition.xyz);
    float amount = 1.0 - exp(-pow(dist * density, 1.6));
    amount *= mix(1.0, 0.55, clamp(P.y / 60.0, 0.0, 1.0));
    return mix(color, scene.fog.rgb, clamp(amount, 0.0, 0.6));  // jamais un mur : les reliefs restent lisibles
}
