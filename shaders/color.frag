#version 450
#extension GL_GOOGLE_include_directive : require
// Décor à couleur par sommet. params.y : genre de surface détaillé en coordonnées du monde (15 gazon, 16 enrobé,
// 17 trottoir, 18 bordure, 19 marquage, 25 parquet, 26 carrelage, 27 moquette, 28 béton ciré, 34 enduit peint des
// murs : voir surface.glsl) ; 0 = couleur telle quelle. Le gazon fonce quand le terrain est mouillé.
layout(location = 0) in vec4 inColor;
layout(location = 1) in vec3 inWorldPosition;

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
    vec4 lightCount;  // z : humidité du terrain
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

layout(push_constant) uniform Push {
    mat4 model;
    vec4 tint;
    vec4 params;
} pc;

layout(location = 0) out vec4 outColor;

#include "surface.glsl"
#include "shadow.glsl"
#include "surface_textures.glsl"
#include "pbr.glsl"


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
    outColor = inColor;
    if (fadeOut(inWorldPosition)) discard;
    float kind = pc.params.y;
    // Normale de la face (dérivées), tournée vers la caméra ; n reçoit ensuite le relief de la matière.
    vec3 nGeo = normalize(cross(dFdx(inWorldPosition), dFdy(inWorldPosition)));
    if (dot(nGeo, scene.cameraPosition.xyz - inWorldPosition) < 0.0) nGeo = -nGeo;
    vec3 n = nGeo;
    if (kind > 33.5 && kind < 34.5) {
        outColor.rgb = paintedWallAlbedo(outColor.rgb, inWorldPosition);
    } else if (kind > 24.5 && kind < 28.5) {  // sols intérieurs posés par le moteur : matière, joints et bouts de lames
        outColor.rgb = floorAlbedo(outColor.rgb, inWorldPosition.xz, kind, true);
    } else if (kind > 0.5) {
        outColor.rgb = groundAlbedo(outColor.rgb, inWorldPosition.xz, kind);
        if (kind > 14.5 && kind < 15.5) outColor.rgb *= mix(1.0, 0.8, scene.lightCount.z);  // gazon mouillé
    }
    if (kind > 0.5) applySurfaceLibrary(outColor.rgb, n, inWorldPosition, nGeo, kind);  // grain et relief scannés
    if (pc.params.x > 0.5) {
        // Décor éclairé (murs, sols, terrain) : normale de la face (dérivées), lumière du jour teintée par le ciel et le
        // sol, rebond du sol, lampes (avec leurs ombres), ombres portées du soleil (teinte mauve), brouillard.
        // Même lumière que les modèles (mesh.frag) : soleil sur les faces tournées vers lui, ciel seulement à l'ombre
        // (environ un tiers : volumes et ombres lisibles), rebond du sol, lampes ; la teinte du décor suit l'heure
        // (decorLight : nuit bleutée, soir doré).
        vec3 hemi = hemisphereTint(n);
        float ndl = dot(n, -scene.keyDirection.xyz);
        float sun = shadowAt(inWorldPosition, nGeo);
        float lit = smoothstep(-0.15, 0.8, ndl) * sun;
        vec3 tint = scene.decorLight.rgb / max(dot(scene.decorLight.rgb, vec3(0.3333)), 0.05);
        vec3 shade = vec3(0.84, 0.82, 0.88) * (0.30 + scene.ambient.rgb * 1.4) * hemi * shadeDirection(n);
        vec3 light;
        if (hasSkyIrradiance()) {  // ville et terrain : soleil physique + lumière du ciel (comme mesh.frag)
            light = scene.keyColor.rgb * max(ndl, 0.0) * sun + skyIrradiance(n);
        } else {
            light = mix(shade, scene.keyColor.rgb * mix(vec3(1.0), hemi, 0.25), lit) * mix(vec3(1.0), tint, 0.35);
            light += groundBounce(n, inWorldPosition);
        }
        int count = int(scene.lightCount.x);
        for (int i = 0; i < count; ++i) {
            vec3 d = scene.lightPosition[i].xyz - inWorldPosition;
            float att = clamp(1.0 - dot(d, d) / (scene.lightPosition[i].w * scene.lightPosition[i].w), 0.0, 1.0);
            float near = smoothstep(0.0, 1.0, length(d));  // tout contre la lampe : adouci, pas de tache brûlée
            light += scene.lightColor[i].rgb * att * att * near * lampShadow(i, inWorldPosition, nGeo);
        }
        vec3 albedo = outColor.rgb;
        outColor.rgb *= light;
        // Matière physique (pbr.glsl) : parquet vitrifié, carrelage, béton ciré... reflètent soleil, lampes et ciel.
        if (kind > 0.5) {
            outColor.rgb = applyPbr(outColor.rgb, albedo, n, normalize(scene.cameraPosition.xyz - inWorldPosition), inWorldPosition,
                                    kind, sun, 0.0);
        }
        outColor.rgb = applyFog(outColor.rgb, inWorldPosition);
    }
}
