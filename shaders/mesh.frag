#version 450
#extension GL_GOOGLE_include_directive : require
// Personnages : couleur de base (texture sRGB) éclairée en espace linéaire.
// Rendu semi-réaliste façon Sims 4 (plan « un beau jeu qui marche », docs/plan-beau-jeu.md).
layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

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
    mat4 shadowMatrix[3];
    vec4 shadowSplits;
    vec4 shadowTexel;
    vec4 fog;
    vec4 skyLight;
    vec4 groundLight;
    mat4 pointShadowMatrix[12];
    vec4 pointShadowLights[2];
    vec4 focus;
    vec4 skyIrradiance[9];
} scene;

layout(set = 0, binding = 1) uniform sampler2DArrayShadow shadowMap;
layout(set = 0, binding = 2) uniform sampler2DArrayShadow pointShadowMap;
layout(set = 0, binding = 3) uniform sampler2DArray surfaceAlbedo;  // bibliothèque de matières (surface_textures.glsl)
layout(set = 0, binding = 4) uniform sampler2DArray surfaceNormal;

layout(set = 2, binding = 0) uniform sampler2D baseColorTexture;
layout(set = 2, binding = 1) uniform sampler2D normalTexture;  // relief en espace tangent (plat si le matériau n'en a pas)

layout(push_constant) uniform Push {
    mat4 model;
    vec4 baseColor;
    vec4 params;
    vec4 surface;  // x : 1 = feuillage de la végétation (voir mesh.vert) ; z : genre d'eau, w : profondeur (m)
    vec4 glow;     // x : abat-jour allumé ; y : force du relief (0 : aucun) ; z : répétitions du relief par unité d'UV
} pc;

layout(location = 0) out vec4 outColor;

#include "surface.glsl"
#include "shadow.glsl"
#include "surface_textures.glsl"
#include "pbr.glsl"

// Relief d'une carte de normales sans tangentes précalculées : repère déduit des dérivées de la position et des UV
// (« cotangent frame »). Cartes au format OpenGL (vert = haut de l'image = v décroissant).
vec3 applyNormalMap(vec3 n, float strength, float tiling) {
    vec2 uv = inUv * tiling;
    vec3 dp1 = dFdx(inWorldPosition);
    vec3 dp2 = dFdy(inWorldPosition);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, n);
    vec3 dp1perp = cross(n, dp1);
    vec3 t = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 b = dp2perp * duv1.y + dp1perp * duv2.y;
    float len = max(dot(t, t), dot(b, b));
    if (len < 1e-20) return n;
    float inv = inversesqrt(len);
    vec3 m = texture(normalTexture, uv).xyz * 2.0 - 1.0;
    m.y = -m.y;
    m.xy *= strength;
    return normalize(mat3(t * inv, b * inv, n) * m);
}

// Reflet spéculaire physique (GGX) : distribution des micro-facettes, visibilité de Smith, Fresnel de Schlick.
float ggxSpecular(vec3 n, vec3 v, vec3 l, float roughness, float f0) {
    vec3 h = normalize(v + l);
    float ndl = max(dot(n, l), 0.0);
    float ndv = max(dot(n, v), 1e-3);
    float ndh = max(dot(n, h), 0.0);
    float a = roughness * roughness;
    float a2 = a * a;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    float distribution = a2 / (3.14159 * d * d);
    float k = a * 0.5;
    float visibility = 0.25 / ((ndl * (1.0 - k) + k) * (ndv * (1.0 - k) + k));
    float fresnel = f0 + (1.0 - f0) * pow(1.0 - max(dot(v, h), 0.0), 5.0);
    return distribution * visibility * fresnel * ndl;
}

float wrapLight(vec3 n, vec3 towardLight, float wrap) {
    return clamp((dot(n, towardLight) + wrap) / (1.0 + wrap), 0.0, 1.0);
}

// ------------------------------------------------------------------------------------------------- eau
// Hauteur de la surface (sans unité) : houles croisées + clapot de bruit, qui avancent avec le temps.
float waves(vec2 p, float t) {
    float h = sin(dot(p, vec2(0.8, 0.6)) * 1.1 + t * 1.2) * 0.5;
    h += sin(dot(p, vec2(-0.5, 0.85)) * 1.9 + t * 1.7) * 0.3;
    h += sin(dot(p, vec2(0.95, -0.3)) * 3.3 + t * 2.3) * 0.15;
    h += (noise(p * 2.5 + vec2(t * 0.35, t * 0.2)) + 0.5 * noise(p * 5.1 - vec2(t * 0.5, -t * 0.3))) * 0.35;
    return h;
}

// Reflets lumineux du fond (caustiques) : lignes claires mouvantes, comme la lumière filtrée par les vaguelettes.
float caustics(vec2 p, float t) {
    float c = noise(p * 2.2 + vec2(t * 0.45, t * 0.3)) + noise(p * 3.1 - vec2(t * 0.35, -t * 0.4));
    return pow(1.0 - abs(sin(c * 3.14159)), 7.0);
}

// ------------------------------------------------------------------------------------------------- sable, roches
// Sable : taches de couleur, rides laissées par le vent (relief), grain, débris de coquillages, grains qui scintillent.
// wet : sable mouillé (plus sombre, rides lissées par la mer).
void sandDetail(inout vec3 albedo, inout vec3 n, vec3 v, bool wet) {
    vec2 p = inWorldPosition.xz;
    float patches = fbm2(p * 0.12);
    vec2 wind = normalize(vec2(0.82, 0.57));
    float warp = fbm2(p * 0.45) * 5.0;
    float phase = dot(p, wind) * 7.0 + warp;
    float amount = smoothstep(0.35, 0.65, fbm2(p * 0.06 + 3.7)) * (wet ? 0.25 : 1.0);
    float ripple = sin(phase);
    // pente des rides : dérivée de sin(phase) le long du vent
    vec2 slope = wind * cos(phase) * 0.09 * amount;
    float grain = noise(p * 55.0) - 0.5;
    vec3 bump = vec3(-slope.x + grain * 0.05, 0.0, -slope.y + (noise(p * 61.0 + 4.0) - 0.5) * 0.05);
    n = normalize(n + bump * smoothstep(0.6, 0.95, n.y));
    albedo *= 0.9 + 0.16 * patches + 0.07 * grain;
    albedo *= 1.0 - 0.05 * ripple * amount;
    // débris : petits éclats de coquillages clairs et graviers sombres
    vec2 cell = floor(p * 18.0);
    float pick = hash(cell);
    if (pick > 0.992) albedo = mix(albedo, vec3(0.97, 0.94, 0.9), 0.75);
    else if (pick < 0.006) albedo *= 0.62;
    if (wet) {
        albedo *= 0.7;
    } else {
        // scintillement : quelques grains accrochent le soleil selon l'angle de vue
        float spark = step(0.9975, hash(floor(p * 70.0) + floor(v.xz * 14.0)));
        albedo += vec3(0.5) * spark * clamp(dot(scene.keyColor.rgb, vec3(0.3333)), 0.0, 1.0);
    }
}

// Roche : veines et strates, fissures sombres, lichens clairs, relief fin, pied assombri (contact avec le sol, ligne
// d'eau) ; mossy : mousse sur les faces tournées vers le ciel.
void rockDetail(inout vec3 albedo, inout vec3 n, bool mossy) {
    vec3 P = inWorldPosition;
    float c = fbm3(P * 1.6);
    float strata = sin(P.y * 8.0 + fbm3(P * 0.7) * 5.0);
    float e = 0.04;
    vec3 Q = P * 3.2;
    float h0 = fbm3(Q);
    vec3 grad = vec3(fbm3(Q + vec3(e, 0, 0)) - h0, fbm3(Q + vec3(0, e, 0)) - h0, fbm3(Q + vec3(0, 0, e)) - h0) / e;
    n = normalize(n - (grad - n * dot(grad, n)) * 0.22);
    albedo *= 0.78 + 0.34 * c + 0.05 * strata;
    float crack = 1.0 - smoothstep(0.0, 0.035, abs(noise3(P * 2.4) - 0.5));
    albedo *= 1.0 - 0.38 * crack;
    float lichen = smoothstep(0.68, 0.78, noise3(P * 5.0 + 7.0));
    albedo = mix(albedo, albedo * vec3(1.18, 1.16, 0.98) + vec3(0.06, 0.06, 0.02), lichen * 0.55);
    albedo *= mix(0.68, 1.0, smoothstep(0.02, 0.45, P.y));
    if (mossy) {
        float moss = smoothstep(0.5, 0.8, n.y + (fbm3(P * 2.2) - 0.5) * 0.6);
        vec3 green = vec3(0.34, 0.5, 0.2) * (0.8 + 0.4 * noise3(P * 9.0));
        albedo = mix(albedo, green, moss);
    }
}

// Carrelage d'une paroi ou du fond : carreaux de 25 cm, joints clairs, reflets lumineux qui dansent.
vec3 poolTiles(vec3 base, vec2 c, float t, float daylight, float light) {
    vec2 cell = abs(fract(c * 4.0) - 0.5);
    float grout = smoothstep(0.43, 0.48, max(cell.x, cell.y)) * fineDetail(c, 0.05);
    vec3 tile = mix(base * 1.28 + vec3(0.06), mix(base, vec3(0.9), 0.5), grout);
    return tile + vec3(0.9, 0.97, 1.0) * caustics(c * 1.6, t) * 0.45 * daylight * light;
}

// Bassin d'une piscine vu au travers de l'eau (« intérieur » calculé, sans géométrie) : la surface porte des
// coordonnées 0..1 d'un bord à l'autre ; leurs dérivées donnent la taille du bassin et ses axes. Le rayon réfracté
// rencontre une paroi ou le fond ; le carrelage y est dessiné, assombri par la profondeur et le trajet dans l'eau.
// Sans coordonnées (bassin rond d'une fontaine) : fond fictif à la profondeur donnée.
vec3 poolInterior(vec3 base, vec3 r, float depth, float t, float daylight, vec2 floorPoint, float path, vec3 deep) {
    vec3 dpx = dFdx(inWorldPosition);
    vec3 dpy = dFdy(inWorldPosition);
    vec2 dux = dFdx(inUv);
    vec2 duy = dFdy(inUv);
    float det = dux.x * duy.y - dux.y * duy.x;
    if (abs(det) < 1e-12 || length(inUv) < 1e-6 && length(dux) < 1e-9) {
        vec3 floorColor = poolTiles(base, floorPoint, t, daylight, 1.0);
        return mix(deep, floorColor, exp(-path * 0.32));
    }
    vec3 tu = (dpx * duy.y - dpy * dux.y) / det;   // dP/du : un bord du bassin
    vec3 tv = (dpy * dux.x - dpx * duy.x) / det;   // dP/dv : l'autre bord
    float width = length(tu);
    float length_ = length(tv);
    vec3 eu = tu / max(width, 1e-4);
    vec3 ev = tv / max(length_, 1e-4);
    vec3 o = vec3(clamp(inUv.x, 0.0, 1.0) * width, 0.0, clamp(inUv.y, 0.0, 1.0) * length_);
    vec3 rl = vec3(dot(r, eu), min(r.y, -0.02), dot(r, ev));
    float tx = rl.x > 1e-4 ? (width - o.x) / rl.x : rl.x < -1e-4 ? -o.x / rl.x : 1e6;
    float tz = rl.z > 1e-4 ? (length_ - o.z) / rl.z : rl.z < -1e-4 ? -o.z / rl.z : 1e6;
    float ty = depth / -rl.y;
    float hitT = min(ty, min(tx, tz));
    vec3 hit = o + rl * hitT;
    vec3 color;
    if (hitT == ty) {                                 // fond : carrelage, ombre douce au pied des parois
        float edge = min(min(hit.x, width - hit.x), min(hit.z, length_ - hit.z));
        color = poolTiles(base, hit.xz, t, daylight, 1.0) * mix(0.72, 1.0, smoothstep(0.0, 0.6, edge));
    } else {                                          // paroi : carrelage, plus sombre en descendant
        vec2 c = vec2(hitT == tx ? hit.z : hit.x, hit.y);
        color = poolTiles(base, c, t, daylight, 0.5) * mix(0.68, 1.0, smoothstep(-depth, 0.0, hit.y));
    }
    return mix(deep, color, exp(-hitT * 0.32));
}

// Eau : genre 1 piscine (fond carrelé vu au travers de l'eau), 2 mer (houle, reflet du ciel), 3 eau naturelle
// (trouble, calme). Réfraction vers un fond fictif à la profondeur donnée, absorption selon le trajet dans l'eau,
// reflet du ciel selon l'angle (Fresnel), éclats du soleil et des lampes.
vec3 shadeWater(vec3 base, vec3 geoNormal, vec3 v, float kind, float depth) {
    float t = scene.lightCount.y;
    vec2 p = inWorldPosition.xz;
    float scale = kind > 1.5 && kind < 2.5 ? 0.6 : kind > 2.5 ? 1.4 : 2.2;
    float strength = kind > 1.5 && kind < 2.5 ? 0.32 : kind > 2.5 ? 0.07 : 0.11;
    vec2 q = p * scale;
    float e = 0.06;
    float h0 = waves(q, t);
    vec2 grad = vec2(waves(q + vec2(e, 0.0), t) - h0, waves(q + vec2(0.0, e), t) - h0) / e;
    vec3 waveNormal = normalize(vec3(-grad.x * strength, 1.0, -grad.y * strength));
    // Seules les surfaces horizontales ondulent (jets, filets d'eau verticaux : normale d'origine).
    vec3 n = normalize(mix(geoNormal, waveNormal, smoothstep(0.6, 0.95, geoNormal.y)));
    float ndv = max(dot(n, v), 0.0);
    float daylight = clamp(dot(scene.keyColor.rgb, vec3(0.3333)), 0.0, 1.2);

    // Corps de l'eau : ce qu'on voit au travers.
    vec3 r = refract(-v, n, 0.75);
    float path = depth / max(-r.y, 0.18);
    vec2 floorPoint = p + r.xz * path;
    vec3 deep = base * vec3(0.45, 0.6, 0.72);
    vec3 body;
    if (kind < 1.5) {                                  // piscine : bassin carrelé vu au travers de l'eau
        body = poolInterior(base, r, depth, t, daylight, floorPoint, path, deep);
    } else if (kind < 2.5) {                           // mer : bleu plus profond vers le large, éclats d'écume
        float tone = noise(p * 0.03) * 0.25 + noise(p * 0.11 + t * 0.02) * 0.12;
        body = mix(base * 0.82, base * 1.08, tone + 0.35);
        float cap = smoothstep(0.78, 0.92, noise(q * 1.7 + vec2(t * 0.6, t * 0.25)) * (0.6 + 0.4 * sin(h0 * 3.0)));
        body = mix(body, vec3(0.95, 0.98, 1.0), cap * 0.35);
    } else {                                           // eau naturelle : trouble, fond sombre à peine visible
        float transmit = exp(-path * 1.1);
        body = mix(base * vec3(0.6, 0.72, 0.62), base * 1.05 + vec3(0.03, 0.04, 0.0), transmit);
    }
    // Éclairage du corps de l'eau : lumière du jour et ambiance (l'eau ne prend pas d'ombre « dessinée »).
    vec3 light = scene.keyColor.rgb * 0.82 + scene.ambient.rgb * 1.6 + scene.fillColor.rgb;

    // Reflet du ciel : plus fort en vue rasante.
    vec3 rd = reflect(-v, n);
    vec3 sky = mix(vec3(0.66, 0.8, 0.93), vec3(0.86, 0.93, 0.99), clamp(rd.y, 0.0, 1.0)) * daylight;
    float fresnel = 0.03 + 0.97 * pow(1.0 - ndv, 5.0);
    fresnel *= kind > 2.5 ? 0.7 : 1.0;
    vec3 color = mix(body * light, sky, clamp(fresnel, 0.0, 0.85));

    // Éclats du soleil : reflet net, découpé (scintillement), et lampes la nuit.
    vec3 hv = normalize(-scene.keyDirection.xyz + v);
    float sharp = kind > 1.5 && kind < 2.5 ? 220.0 : 160.0;
    float glint = smoothstep(0.25, 0.55, pow(max(dot(n, hv), 0.0), sharp)) * shadowAt(inWorldPosition, vec3(0.0, 1.0, 0.0));
    color += scene.keyColor.rgb * glint * 1.1;
    int count = int(scene.lightCount.x);
    for (int i = 0; i < count; ++i) {
        vec3 d = scene.lightPosition[i].xyz - inWorldPosition;
        float att = clamp(1.0 - dot(d, d) / (scene.lightPosition[i].w * scene.lightPosition[i].w), 0.0, 1.0);
        vec3 l = normalize(d);
        color += scene.lightColor[i].rgb * att * (0.25 * max(dot(n, l), 0.0) * body
                 + 0.7 * smoothstep(0.3, 0.7, pow(max(dot(n, normalize(l + v)), 0.0), 90.0)));
    }
    return color;
}

// Véhicules : 50 carrosserie (peinture vernie), 51 vitres, 52 pneus, 53 chromes, 54 coques peintes des bateaux.
// Aucun motif attaché à la position du monde : les véhicules roulent, seuls la lumière et les reflets comptent.
vec3 shadeVehicle(vec3 color, vec3 albedo, vec3 n, vec3 v, float kind) {
    vec3 r = reflect(-v, n);
    vec3 env = environment(r);
    float ndv = max(dot(n, v), 0.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
    vec3 hv = normalize(-scene.keyDirection.xyz + v);
    float ndh = max(dot(n, hv), 0.0);
    float sun = 0.0;
    if (kind < 50.5) {                                     // carrosserie : vernis + reflet métallique
        color = mix(color, env, clamp(fresnel * 0.65 + 0.07, 0.0, 1.0));
        color += albedo * scene.keyColor.rgb * pow(ndh, 30.0) * 0.18;
        sun = smoothstep(0.5, 0.8, pow(ndh, 400.0)) * 1.2;
    } else if (kind < 51.5) {                              // vitres : sombres, teintées, reflet du ciel
        color = mix(albedo * 0.28 * clamp(dot(scene.keyColor.rgb, vec3(0.3333)), 0.2, 1.0), env, 0.3 + 0.6 * fresnel);
        sun = smoothstep(0.5, 0.8, pow(ndh, 600.0)) * 1.4;
        // Pluie sur les vitres verticales : gouttes posées et gouttes qui ruissellent en laissant une traînée.
        float wet = max(scene.lightCount.z, scene.lightCount.w);
        if (wet > 0.02 && abs(n.y) < 0.6) {
            vec2 g = vec2(inWorldPosition.x + inWorldPosition.z, inWorldPosition.y);
            float t = scene.lightCount.y;
            vec2 cell = floor(g * vec2(18.0, 14.0));
            vec2 local = fract(g * vec2(18.0, 14.0)) - 0.5;
            float sitting = step(0.55, hash(cell)) * smoothstep(0.32, 0.2, length(local * vec2(1.0, 1.4)));
            float column = floor(g.x * 9.0);
            float speed = 0.25 + hash(vec2(column, 3.0)) * 0.5;
            float head = fract(-t * speed * 0.35 + hash(vec2(column, 9.0)));
            float y = fract(g.y * 0.6);
            float dx = abs(fract(g.x * 9.0) - 0.5);
            float trail = smoothstep(0.06, 0.0, dx) * smoothstep(head, head + 0.25, y) * smoothstep(head + 0.6, head + 0.25, y);
            float drop = smoothstep(0.12, 0.0, length(vec2(dx * 1.4, (y - head) * 3.0)));
            float water = clamp(sitting * scene.lightCount.z + (trail * 0.5 + drop) * scene.lightCount.w, 0.0, 1.0) * wet;
            color = mix(color, env * 1.25 + vec3(0.06), water * 0.6);
        }
    } else if (kind < 52.5) {                              // pneus : caoutchouc mat
        color *= 0.85;
        color += vec3(0.05) * pow(1.0 - ndv, 2.0);
    } else if (kind < 53.5) {                              // chromes : miroir
        color = mix(color * 0.4, env * (albedo + 0.25), 0.8);
        sun = smoothstep(0.4, 0.75, pow(ndh, 250.0)) * 1.5;
    } else {                                               // coques peintes
        color = mix(color, env, fresnel * 0.3);
        sun = smoothstep(0.5, 0.8, pow(ndh, 120.0)) * 0.4;
    }
    color += scene.keyColor.rgb * sun;
    int count = int(scene.lightCount.x);                   // lampadaires la nuit
    for (int i = 0; i < count; ++i) {
        vec3 d = scene.lightPosition[i].xyz - inWorldPosition;
        float att = clamp(1.0 - dot(d, d) / (scene.lightPosition[i].w * scene.lightPosition[i].w), 0.0, 1.0);
        float s = pow(max(dot(n, normalize(normalize(d) + v)), 0.0), 200.0);
        color += scene.lightColor[i].rgb * att * smoothstep(0.4, 0.8, s) * (kind > 51.5 && kind < 52.5 ? 0.0 : 0.8);
    }
    return color;
}

// Yeux (tools/blender/build_eyes.py, tools/art/paint_eyes.py) : coordonnées de texture en projection plane le long du
// regard (u = 0,5 + x / 2R), iris de rayon EYE_IRIS (mêmes valeurs que paint_eyes.py). L'iris est un disque plat
// enfoncé sous la cornée bombée : on le lit là où le rayon réfracté par la cornée (indice 1,376) le rencontre.
const float EYE_IRIS = 0.21;
const float EYE_BULGE = 0.045;
const float EYE_CORNEA_DEG = 34.0;
vec2 gEyeUv = vec2(0.5);   // coordonnées de l'œil de ce pixel (après réfraction), pour l'ombre des paupières
// Normale lisse du globe (sphère parfaite, d'après les coordonnées de l'œil) : le maillage, calé dans l'œil MakeHuman
// d'origine pour ne jamais sortir des paupières, en garde les facettes ; leurs normales décalaient l'iris lu à travers
// la cornée et cassaient les reflets.
vec3 gEyeNormal = vec3(0.0);

vec2 eyeRefract(vec2 uv, vec3 n, vec3 v) {
    // Repère de l'œil déduit des dérivées : t suit u, b suit v, le regard est leur normale.
    vec3 dp1 = dFdx(inWorldPosition);
    vec3 dp2 = dFdy(inWorldPosition);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    if (abs(det) < 1e-12) return uv;
    vec3 t = normalize((dp1 * duv2.y - dp2 * duv1.y) / det);
    vec3 b = normalize((dp2 * duv1.x - dp1 * duv2.x) / det);
    vec3 g = normalize(cross(t, b));
    if (dot(g, n) < 0.0) g = -g;
    vec2 p = (uv - 0.5) * 2.0;           // position sur le disque, en rayons du globe
    float rho = length(p);
    n = normalize(t * p.x + b * p.y + g * sqrt(max(1.0 - rho * rho, 0.0)));
    gEyeNormal = n;
    if (rho > EYE_IRIS * 2.0 + 0.12) return uv;   // blanc de l'œil : pas de réfraction
    // Hauteur de la cornée au-dessus du plan de l'iris (en rayons) : sphère + bombement, plan de l'iris au limbe.
    float theta = degrees(asin(clamp(rho, 0.0, 1.0)));
    float bump = EYE_BULGE * pow(max(0.0, 1.0 - pow(theta / EYE_CORNEA_DEG, 2.0)), 1.5);
    float irisPlane = sqrt(1.0 - pow(EYE_IRIS * 2.0, 2.0));
    float depth = max(sqrt(max(1.0 - rho * rho, 0.0)) * (0.92 + bump) - irisPlane, 0.0);
    vec3 r = refract(-v, n, 1.0 / 1.376);
    vec3 rl = vec3(dot(r, t), dot(r, b), dot(r, g));
    vec2 shift = rl.xy / max(-rl.z, 0.2) * depth;  // en rayons
    float inside = 1.0 - smoothstep(EYE_IRIS * 2.0 - 0.02, EYE_IRIS * 2.0 + 0.12, rho);
    return uv + shift * 0.5 * inside;
}

// Personnages (genre imposé par CharacterAssembly) : 40 peau, 41 cheveux, 42 yeux, 43 vêtements, 44 chaussures.
// Rendu semi-réaliste façon Sims 4 : lumière en dégradé lisse, peau au brillant large et discret, cheveux et yeux aux
// reflets doux, ni contour ni liseré.
vec3 shadeCharacter(vec3 color, vec3 albedo, vec3 n, vec3 v, float ndl, float kind) {
    vec3 hv = normalize(-scene.keyDirection.xyz + v);
    float ndh = max(dot(n, hv), 0.0);
    float ndv = max(dot(n, v), 0.0);
    vec3 l = -scene.keyDirection.xyz;
    if (kind < 40.5) {                                     // peau
        // Diffusion sous la peau : la limite de l'ombre se réchauffe (la lumière traverse et ressort rougie).
        float band = smoothstep(-0.35, 0.0, ndl) * (1.0 - smoothstep(0.0, 0.45, ndl));
        color += albedo * vec3(0.55, 0.2, 0.1) * band * scene.keyColor.rgb * 0.3;
        // Reflet de la peau : deux lobes GGX (couche grasse fine, couche plus large), Fresnel de 2,8 %.
        float sun = shadowAt(inWorldPosition, normalize(inNormal));
        float spec = ggxSpecular(n, v, l, 0.45, 0.028) * 0.7 + ggxSpecular(n, v, l, 0.65, 0.028) * 0.4;
        color += scene.keyColor.rgb * spec * sun * 0.45;
        int lamps = int(scene.lightCount.x);
        for (int i = 0; i < lamps; ++i) {
            vec3 d = scene.lightPosition[i].xyz - inWorldPosition;
            float att = clamp(1.0 - dot(d, d) / (scene.lightPosition[i].w * scene.lightPosition[i].w), 0.0, 1.0);
            color += scene.lightColor[i].rgb * att * att * ggxSpecular(n, v, normalize(d), 0.5, 0.028) * 0.3;
        }
        // Reflet du ciel en vue rasante (léger).
        color += hemisphereTint(n) * scene.skyLight.rgb * pow(1.0 - ndv, 5.0) * 0.08;
    } else if (kind < 41.5) {                              // cheveux : reflets le long des mèches
        // Sens de la mèche = sens des v croissants de la carte (racine -> pointe), déduit des dérivées ; sinon vers le bas.
        vec3 dpdx = dFdx(inWorldPosition);
        vec3 dpdy = dFdy(inWorldPosition);
        vec2 duvx = dFdx(inUv);
        vec2 duvy = dFdy(inUv);
        float det = duvx.x * duvy.y - duvx.y * duvy.x;
        vec3 strand = abs(det) > 1e-14 ? (dpdy * duvx.x - dpdx * duvy.x) / det : vec3(0.0, -1.0, 0.0);
        strand -= n * dot(strand, n);
        if (dot(strand, strand) < 1e-10) strand = vec3(0.0, -1.0, 0.0) - n * dot(vec3(0.0, -1.0, 0.0), n);
        vec3 t = normalize(strand + vec3(1e-5));
        // Reflets de Kajiya-Kay décalés (écailles de la mèche) : un fin presque blanc, un large teinté par la couleur.
        float shift = (noise(inUv * vec2(90.0, 7.0)) - 0.5) * 0.3;
        vec3 t1 = normalize(t + n * (0.12 + shift));
        vec3 t2 = normalize(t + n * (-0.10 + shift));
        float d1 = dot(t1, hv);
        float d2 = dot(t2, hv);
        float s1 = pow(sqrt(max(1.0 - d1 * d1, 0.0)), 120.0);
        float s2 = pow(sqrt(max(1.0 - d2 * d2, 0.0)), 24.0);
        float sun = shadowAt(inWorldPosition, normalize(inNormal)) * smoothstep(-0.1, 0.3, ndl);
        color += scene.keyColor.rgb * (s1 * 0.018 + albedo * s2 * 0.6) * sun;
    } else if (kind < 42.5) {                              // yeux : cornée humide, ombre des paupières
        vec2 p = (gEyeUv - 0.5) * 2.0;
        float rho = length(p);
        // Ombre de la paupière supérieure et des cils (le haut de l'œil visible) et des coins (le globe s'enfonce sous la
        // peau) ; p.y croît vers le bas (v de la texture).
        float up = -p.y;
        float lid = (1.0 - 0.5 * smoothstep(-0.05, 0.32, up)) * (1.0 - 0.35 * smoothstep(0.35, 0.75, abs(p.x)));
        color *= lid;
        // Le blanc de l'œil diffuse doucement (pas de face noire côté ombre).
        color = mix(color, albedo * (scene.keyColor.rgb * 0.5 + scene.ambient.rgb) * lid, 0.2);
        // Cornée : film d'eau lisse, reflet du ciel selon Fresnel, éclat net du soleil, petit point de lumière qui suit
        // la caméra (l'œil vivant).
        float fres = 0.02 + 0.98 * pow(1.0 - ndv, 5.0);
        color += environment(reflect(-v, n)) * fres * 0.5 * lid;
        color += scene.keyColor.rgb * ggxSpecular(n, v, l, 0.07, 0.02) * 0.35 * shadowAt(inWorldPosition, normalize(inNormal));
        vec3 lc = normalize(v + vec3(0.25, 0.45, 0.0));
        color += vec3(1.0) * smoothstep(0.4, 0.8, pow(max(dot(n, normalize(lc + v)), 0.0), 900.0)) * 0.35;
    } else if (kind < 43.5) {                              // vêtements : trame du tissu, plis, duvet en lumière rasante
        float weave = sin(inUv.x * 900.0) * sin(inUv.y * 900.0) * fineDetail(inUv, 0.0015);
        color *= 1.0 + weave * 0.012;  // trame à peine visible (pas de fourmillement)
        // Plis et froissés : crêtes d'un bruit replié, creux légèrement assombris ; dans les coordonnées du vêtement (ils
        // bougent avec lui), atténués de loin.
        float folds = fineDetail(inUv, 0.012);
        float ridge = 1.0 - abs(fbm2(inUv * vec2(7.0, 4.5) + 3.1) * 2.0 - 1.0);
        float crease = pow(ridge, 4.0);
        float soft = fbm2(inUv * 18.0 + 7.7);
        color *= 1.0 - (0.14 * crease - 0.05 * (soft - 0.5)) * folds;
        color += albedo * pow(1.0 - ndv, 3.0) * 0.06 * scene.keyColor.rgb;
    } else if (kind < 44.5) {                              // chaussures : cuir légèrement brillant
        color += scene.keyColor.rgb * smoothstep(0.4, 0.75, pow(ndh, 60.0)) * 0.18;
    } else {                                               // accessoires (bijoux, lunettes) : métal et pierres polis
        // Reflet net teinté par la matière (or, argent, perle), reflet du ciel et du sol, Fresnel en vue rasante.
        float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
        vec3 f0 = mix(vec3(0.04), albedo / max(lum, 0.05) * 0.6, smoothstep(0.15, 0.5, lum));
        float sun = shadowAt(inWorldPosition, normalize(inNormal));
        color = mix(color, color * 0.55, smoothstep(0.15, 0.5, lum));  // un métal est surtout ce qu'il reflète
        color += scene.keyColor.rgb * f0 * ggxSpecular(n, v, l, 0.22, 1.0) * sun;
        vec3 fres = f0 + (1.0 - f0) * pow(1.0 - ndv, 5.0);
        color += environment(reflect(-v, n)) * fres * 0.35;
    }
    return color;
}


// Décor entre la caméra et le personnage suivi (scene.focus : sa tête, w = rayon) : estompé en trame (une partie des
// pixels n'est pas dessinée, motif de Bayer 4 x 4), pour qu'un mur ou un arbre ne le cache jamais.
bool hidesFocus(vec3 p) {
    if (scene.focus.w <= 0.0) return false;
    vec3 c = scene.cameraPosition.xyz;
    vec3 d = scene.focus.xyz - c;
    float len = length(d);
    if (len < 1.0) return false;
    d /= len;
    float t = dot(p - c, d);
    if (t < 0.3 || t > len - 0.7) return false;
    float r = scene.focus.w * (0.35 + 0.65 * t / len);
    return length(p - c - d * t) < r;
}
bool fadeOut(vec3 p) {
    if (!hidesFocus(p)) return false;
    const float bayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 q = ivec2(gl_FragCoord.xy) % 4;
    return bayer[q.y * 4 + q.x] / 16.0 < 0.7;   // 70 % des pixels retirés
}

void main() {
    vec2 uv = inUv;
    if (pc.surface.z > 41.5 && pc.surface.z < 42.5) {  // yeux : l'iris vu à travers la cornée
        uv = eyeRefract(inUv, normalize(gl_FrontFacing ? inNormal : -inNormal), normalize(scene.cameraPosition.xyz - inWorldPosition));
        gEyeUv = uv;
    }
    vec4 base = texture(baseColorTexture, uv) * pc.baseColor;
    if (pc.baseColor.r <= -0.999) {
        // Vêtement recoloré (couleur choisie dans le créateur, codée -1 - teinte) : la luminance de la texture, rapportée
        // à sa moyenne (dernier niveau de mipmap), module la couleur choisie : motif, plis et coutures gardés.
        vec4 tex = texture(baseColorTexture, inUv);
        const vec3 kLum = vec3(0.2126, 0.7152, 0.0722);
        // Moyenne des texels visibles : les zones transparentes (bords des mèches de cheveux) ne comptent pas.
        vec4 mean = textureLod(baseColorTexture, inUv, 14.0);
        float average = max(dot(mean.rgb, kLum) / max(mean.a, 0.25), 0.04);
        float shade = clamp(dot(tex.rgb, kLum) / average, 0.0, 1.6);
        base = vec4((-pc.baseColor.rgb - 1.0) * mix(1.0, shade, 0.75), tex.a * pc.baseColor.a);
    }
    if (!(pc.surface.z > 39.5 && pc.surface.z < 45.5) && fadeOut(inWorldPosition)) discard;   // pas les personnages
    bool foliage = pc.surface.x > 0.5 && pc.surface.x < 1.5;
    if (foliage) {
        // Les mipmaps moyennent l'alpha : de loin, les feuilles découpées s'amincissaient jusqu'à disparaître.
        // On rehausse l'alpha selon le niveau de mipmap (la couverture du feuillage reste la même à toute distance).
        base.a *= 1.0 + max(0.0, textureQueryLod(baseColorTexture, inUv).x) * 0.3;
    }
    if (pc.params.x > 0.0 && base.a < pc.params.x) {
        discard;
    }
    vec3 n = normalize(inNormal);
    // Feuillage : normales de la couronne entière (volume arrondi), identiques des deux côtés de chaque carte.
    if (!gl_FrontFacing && !foliage) {
        n = -n;
    }
    if (dot(gEyeNormal, gEyeNormal) > 0.5) n = gEyeNormal;  // yeux : normale lisse du globe (eyeRefract)
    vec3 v = normalize(scene.cameraPosition.xyz - inWorldPosition);
    float kind = pc.surface.z;
    vec3 nSmooth = n;
    if (pc.glow.y > 0.0) {
        // Relief : atténué de loin (les mipmaps l'aplatissent déjà ; évite le fourmillement).
        float far = clamp(length(scene.cameraPosition.xyz - inWorldPosition) / 12.0, 0.0, 1.0);
        n = applyNormalMap(n, pc.glow.y * (1.0 - 0.7 * far), pc.glow.z);
    }
    if (kind > 0.5 && kind < 9.5) {  // eau (mer, piscines, bassins, mares)
        outColor = vec4(applyFog(shadeWater(base.rgb, n, v, kind, pc.surface.w), inWorldPosition), base.a);
        return;
    }
    vec3 nGeo = nSmooth;  // normale de la géométrie (avant les reliefs : carte de normales, détails)
    bool wetSand = kind > 11.5 && kind < 12.5;
    if (kind > 10.5 && kind < 12.5) {
        sandDetail(base.rgb, n, v, wetSand);
    } else if (kind > 12.5 && kind < 14.5) {
        rockDetail(base.rgb, n, kind > 13.5);
    } else if (kind > 14.5 && kind < 19.5) {  // gazon, enrobé, trottoir, bordure, marquage (surface.glsl)
        base.rgb = groundAlbedo(base.rgb, inWorldPosition.xz, kind);
    } else if (kind > 19.5 && kind < 24.5) {  // murs et toits : enduit, brique, pierre, tôle, tuiles (surface.glsl)
        wallDetail(base.rgb, n, inWorldPosition, kind);
    } else if (kind > 24.5 && kind < 28.5) {  // sols intérieurs des lieux (joints modélisés)
        base.rgb = floorAlbedo(base.rgb, inWorldPosition.xz, kind, false);
    } else if (kind > 28.5 && kind < 33.5) {  // meubles : bois, tissu, laque, métal, céramique
        furnitureDetail(base.rgb, n, inWorldPosition, kind);
    }
    applySurfaceLibrary(base.rgb, n, inWorldPosition, nGeo, kind);  // grain et relief scannés (murs, sols, chaussées)

    // Rendu semi-réaliste façon Sims 4 (phase 1 du plan, lumière) : en ville et sur les terrains, soleil physique (la face
    // reçoit selon son angle) et vraie lumière du ciel (harmoniques sphériques du ciel de l'heure) ; au studio (menus,
    // créateur), dégradé enveloppant d'origine.
    float ndl = dot(n, -scene.keyDirection.xyz);
    float sun = shadowAt(inWorldPosition, nGeo);  // ombres portées (arbres, maisons, personnages)
    bool character = kind > 39.5 && kind < 45.5;
    // Personnages : dégradé un peu plus enveloppant (la lumière tourne autour du visage).
    float lit = (character ? smoothstep(-0.25, 0.85, ndl) : smoothstep(-0.15, 0.8, ndl)) * sun;
    // Pluie : matières mouillées dehors, flaques, ronds des gouttes (surface.glsl).
    float wetGloss = 0.0;
    float puddle = 0.0;
    wetSurface(base.rgb, n, wetGloss, puddle, inWorldPosition, nGeo, kind, scene.lightCount.z, scene.lightCount.w,
               scene.lightCount.y);
    vec3 shadowTint = vec3(0.84, 0.82, 0.88);  // ombre neutre
    bool skin = kind > 39.5 && kind < 40.5;
    if (skin) {
        shadowTint = vec3(0.9, 0.76, 0.72);    // peau : ombres chaudes et naturelles
    } else if (character) {
        shadowTint = vec3(0.84, 0.8, 0.82);    // cheveux, vêtements : ombres neutres
    }
    // Lumière du ciel : le côté à l'ombre prend la teinte du ciel (dessus) ou du sol (dessous) ; rebond du sol.
    vec3 hemi = hemisphereTint(n);
    // Côté à l'ombre : lumière du ciel seulement (environ un tiers du soleil : du volume, des ombres lisibles, comme un vrai
    // plein soleil) ; ombre légèrement bleutée par le ciel (hemi), lumière du soleil chaude.
    vec3 lighting;
    if (hasSkyIrradiance()) {
        // Personnages : léger enroulement (la lumière tourne un peu autour du visage), sinon Lambert exact.
        float direct = character ? clamp((ndl + 0.2) / 1.2, 0.0, 1.0) : max(ndl, 0.0);
        lighting = scene.keyColor.rgb * direct * sun + skyIrradiance(n);
    } else {
        lighting = mix(shadowTint * (0.30 + scene.ambient.rgb * 1.4) * hemi * shadeDirection(n),
                       scene.keyColor.rgb * mix(vec3(1.0), hemi, 0.25), lit);
        lighting += groundBounce(n, inWorldPosition);
    }
    float fill = smoothstep(0.0, 0.25, dot(n, -scene.fillDirection.xyz));
    lighting += scene.fillColor.rgb * fill;
    // Lampes et plafonniers : lumière douce qui décroît jusqu'à la portée, enveloppante (style illustré).
    int count = int(scene.lightCount.x);
    for (int i = 0; i < count; ++i) {
        vec3 d = scene.lightPosition[i].xyz - inWorldPosition;
        float att = clamp(1.0 - dot(d, d) / (scene.lightPosition[i].w * scene.lightPosition[i].w), 0.0, 1.0);
        // Tout contre la lampe (mur qui porte une applique, plafond) : adouci, pas de tache brûlée.
        float near = smoothstep(0.0, 1.0, length(d));
        lighting += scene.lightColor[i].rgb * att * att * near * wrapLight(n, normalize(d), 0.6) * lampShadow(i, inWorldPosition, nGeo);
    }
    vec3 color = base.rgb * lighting;
    if (character) {
        color = shadeCharacter(color, base.rgb, n, v, ndl, kind);
    } else if (kind > 49.5 && kind < 54.5) {
        color = shadeVehicle(color, base.rgb, n, v, kind);
        if (kind > 50.5 && kind < 51.5 && base.a < 0.98) {
            // Verre transparent (fenêtres, vitres des voitures) : on voit au travers ; il ne garde que sa teinte légère et
            // le reflet du ciel, plus opaque en vue rasante (Fresnel), et l'éclat du soleil.
            float ndv = max(dot(n, v), 0.0);
            float fres = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
            vec3 hv = normalize(-scene.keyDirection.xyz + v);
            float glint = smoothstep(0.5, 0.8, pow(max(dot(n, hv), 0.0), 600.0));
            vec3 env = environment(reflect(-v, n));
            // Vitres teintées (voitures : verre déjà foncé dans le modèle, alpha 0,62) : sombres, peu de reflet de ciel,
            // on devine à peine l'intérieur (demandé par le joueur, 1er décembre 2026). Fenêtres des maisons : inchangées.
            float tinted = smoothstep(0.5, 0.6, base.a);
            color = mix(base.rgb * mix(0.35, 0.25, tinted), env, mix(0.55, 0.22, tinted) + 0.45 * fres)
                  + scene.keyColor.rgb * glint * 1.4;
            base.a = clamp(base.a + tinted * 0.34 + fres * 0.6 + glint * 0.8, 0.0, 1.0);
        }
    }
    // Matières du décor et des meubles : rugosité et métal par genre (pbr.glsl) ; mouillées, plus lisses.
    if (!character && !(kind > 49.5 && kind < 54.5)) {
        color = applyPbr(color, base.rgb, n, v, inWorldPosition, kind, sun, wetGloss);
    }
    if (puddle > 0.01) {  // flaque : miroir du ciel et des façades, plus net en vue rasante
        float fres = pow(1.0 - max(dot(n, v), 0.0), 3.0);
        color = mix(color, environment(reflect(-v, n)), puddle * (0.35 + 0.5 * fres));
    }
    if (wetSand) {  // sable mouillé : reflète le ciel en vue rasante, éclat du soleil
        float daylight = clamp(dot(scene.keyColor.rgb, vec3(0.3333)), 0.0, 1.2);
        float fresnel = 0.02 + 0.6 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        color = mix(color, vec3(0.7, 0.82, 0.93) * daylight, fresnel);
        vec3 hv = normalize(-scene.keyDirection.xyz + v);
        color += scene.keyColor.rgb * smoothstep(0.3, 0.6, pow(max(dot(n, hv), 0.0), 120.0)) * 0.6;
    }
    // Abat-jour allumé : le tissu laisse passer une lumière chaude et douce (le halo du post-traitement la diffuse).
    color += base.rgb * vec3(1.0, 0.82, 0.6) * pc.glow.x * 2.4;
    outColor = vec4(applyFog(color, inWorldPosition), base.a);
}
