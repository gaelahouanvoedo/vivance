#version 450
#extension GL_GOOGLE_include_directive : require
// Ciel de la ville (SkyPass) : dégradé selon l'heure (data/tuning/sky.xml), soleil et halo, lune et sa phase,
// étoiles qui scintillent, nuages peints qui dérivent avec le vent (éclairés côté soleil, liseré lumineux), voile de
// poussière de l'harmattan, ciel de pluie. Couleurs linéaires (le framebuffer sRGB applique le gamma).
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform Sky {
    vec4 right;    // xyz : droite × tan(demi-champ horizontal) ; w : temps (s)
    vec4 up;       // xyz : haut × tan(demi-champ vertical) ; w : couverture nuageuse
    vec4 forward;  // xyz : visée ; w : étoiles
    vec4 top;      // rgb : zénith ; w : voile de l'harmattan
    vec4 horizon;  // rgb : horizon ; w : ciel de pluie
    vec4 sun;      // xyz : direction du soleil ; w : rayon apparent (radians)
    vec4 moon;     // xyz : direction de la lune ; w : phase (0 nouvelle, 0,5 pleine)
    vec4 cloud;    // rgb : nuages éclairés ; w : vitesse du vent (m/s)
} pc;

#include "surface.glsl"

float dither(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453) / 255.0 - 0.5 / 255.0;
}

// Densité des nuages en un point de leur couche (km) : formes déformées (bruit replié sur lui-même), bords nets
// mais doux (style peint).
float cloudDensity(vec2 p) {
    vec2 warp = vec2(fbm2(p * 0.9 + vec2(3.1, 7.7)), fbm2(p * 0.9 + vec2(8.3, 2.8)));
    vec2 q = p + warp * 0.9;
    return fbm2(q) * 0.72 + fbm2(q * 2.9 + 11.0) * 0.28;
}

void main() {
    vec2 ndc = uv * 2.0 - 1.0;  // y vers le bas (Vulkan) : le haut de l'écran regarde vers le haut de la caméra
    vec3 dir = normalize(pc.forward.xyz + ndc.x * pc.right.xyz - ndc.y * pc.up.xyz);
    float time = pc.right.w;
    float coverage = pc.up.w;
    float stars = max(pc.forward.w, 0.0);
    float flash = max(-pc.forward.w, 0.0);  // éclair d'orage (codé en négatif : pas d'étoiles sous l'orage)
    float haze = pc.top.w;
    float rain = pc.horizon.w;
    vec3 sunDir = normalize(pc.sun.xyz);
    vec3 moonDir = normalize(pc.moon.xyz);

    // Dégradé : horizon clair, zénith plus profond ; sous l'horizon, l'horizon un peu voilé.
    float h = dir.y;
    vec3 sky = mix(pc.horizon.rgb, pc.top.rgb, pow(smoothstep(-0.02, 0.65, h), 0.7));
    sky = h < 0.0 ? mix(pc.horizon.rgb, pc.horizon.rgb * 0.82, smoothstep(0.0, -0.3, h)) : sky;

    // Soleil : couleur chaude près de l'horizon, halo large et étroit.
    float sunUp = smoothstep(-0.12, 0.02, sunDir.y);
    vec3 sunColor = mix(vec3(1.0, 0.62, 0.38), vec3(1.0, 0.97, 0.9), smoothstep(0.0, 0.3, sunDir.y));
    float cosSun = dot(dir, sunDir);
    float disc = smoothstep(cos(pc.sun.w), cos(pc.sun.w * 0.8), cosSun);
    float glow = pow(max(cosSun, 0.0), 10.0) * 0.22 + pow(max(cosSun, 0.0), 90.0) * 0.45;
    sky += sunColor * glow * sunUp * (1.0 - 0.7 * rain);
    // Lueur rasante de l'aube et du crépuscule, du côté du soleil.
    float twilight = (1.0 - smoothstep(0.0, 0.35, abs(sunDir.y))) * smoothstep(0.35, 0.0, h) * max(dot(normalize(dir.xz + 1e-4),
                     normalize(sunDir.xz + 1e-4)), 0.0);
    sky += vec3(1.0, 0.55, 0.35) * twilight * 0.25 * (1.0 - rain);

    // Étoiles : une par case du ciel au hasard, scintillement, absentes près de l'horizon.
    if (stars > 0.01 && h > 0.0) {
        vec2 sp = vec2(atan(dir.z, dir.x), asin(clamp(h, -1.0, 1.0))) * 120.0;
        vec2 cell = floor(sp);
        float pick = hash(cell);
        if (pick > 0.985) {
            vec2 at = cell + 0.25 + 0.5 * vec2(hash(cell + 1.7), hash(cell + 3.3));
            float d = length(sp - at);
            float twinkle = 0.65 + 0.35 * sin(time * (1.5 + pick * 3.0) + pick * 60.0);
            sky += vec3(1.0, 0.97, 0.92) * smoothstep(0.22, 0.0, d) * twinkle * stars * smoothstep(0.0, 0.2, h) * (pick - 0.985) * 60.0;
        }
    }

    // Lune : disque et sa phase (partie éclairée), lumière cendrée sur le reste, halo doux.
    if (moonDir.y > -0.1) {
        vec3 mr = normalize(cross(vec3(0.0, 1.0, 0.0), moonDir) + vec3(1e-4, 0.0, 0.0));
        vec3 mu = cross(moonDir, mr);
        float size = 0.03;
        vec2 p = vec2(dot(dir, mr), dot(dir, mu)) / size;
        float inside = smoothstep(1.0, 0.92, length(p)) * step(0.0, dot(dir, moonDir));
        float phase = pc.moon.w;
        float k = cos(phase * 6.28318);
        float edge = k * sqrt(max(1.0 - p.y * p.y, 0.0));
        float lit = phase < 0.5 ? smoothstep(edge - 0.08, edge + 0.08, p.x) : smoothstep(-edge - 0.08, -edge + 0.08, -p.x);
        float craters = 0.85 + 0.15 * noise(p * 3.0 + 4.0);
        vec3 moonColor = vec3(0.96, 0.95, 1.0) * craters * mix(0.07, 1.0, lit);
        // De nuit, tout le disque (lumière cendrée) ; de jour, seulement la partie éclairée, pâle.
        float shown = mix(0.35 * lit, 1.0, smoothstep(0.0, 0.3, stars));
        sky = mix(sky, moonColor, inside * shown);
        sky += vec3(0.6, 0.62, 0.85) * pow(max(dot(dir, moonDir), 0.0), 300.0) * 0.25 * stars;
    }

    // Disque du soleil (devant la lune, derrière les nuages).
    sky = mix(sky, sunColor * 1.6, disc * sunUp);

    // Nuages : couche plate à 1 km au-dessus de la ville, dérive avec le vent.
    if (h > 0.0 && coverage > 0.01) {
        float t = 1.0 / max(h, 0.04);
        vec2 p = dir.xz * t * 0.9 + vec2(time, time * 0.35) * pc.cloud.w * 0.0012;
        float d = cloudDensity(p);
        float lo = 0.64 - coverage * 0.42;
        float shape = smoothstep(lo, lo + 0.12, d) * smoothstep(0.02, 0.16, h);
        if (shape > 0.0) {
            vec2 toward = normalize(sunDir.xz + 1e-4) * 0.06;
            float dSun = cloudDensity(p + toward);
            float lit = clamp((d - dSun) * 5.0 + 0.55, 0.0, 1.0);
            lit = smoothstep(0.3, 0.7, lit) * 0.75 + lit * 0.25;  // ombre et lumière en aplats doux (peint)
            vec3 shadow = pc.cloud.rgb * vec3(0.76, 0.72, 0.84);
            vec3 col = mix(shadow, pc.cloud.rgb, lit);
            float rim = shape * (1.0 - shape) * 4.0 * pow(max(cosSun, 0.0), 6.0) * sunUp;
            col += sunColor * rim * 0.55;                      // liseré lumineux côté soleil
            col = mix(col, col * vec3(0.62, 0.64, 0.7), rain);  // nuages de pluie, plus sombres
            sky = mix(sky, col, shape * 0.96);
        }
    }

    // Foudre : un trait brisé du haut du ciel vers l'horizon, dans une direction qui change à chaque éclair.
    if (flash > 0.01 && h > -0.02) {
        float seed = floor(time * 0.37);
        float az = hash(vec2(seed, 1.0)) * 6.2831853;
        float angle = atan(dir.z, dir.x);
        float da = atan(sin(angle - az), cos(angle - az));
        float jag = (noise(vec2(h * 18.0, seed)) - 0.5) * 0.08 + (noise(vec2(h * 60.0, seed + 5.0)) - 0.5) * 0.025;
        float bolt = smoothstep(0.006, 0.0, abs(da - jag)) * smoothstep(0.55, 0.15, h);
        float glowBolt = smoothstep(0.06, 0.0, abs(da - jag)) * smoothstep(0.6, 0.0, h);
        sky += vec3(0.85, 0.88, 1.0) * (bolt * 2.5 + glowBolt * 0.35) * flash;
        sky += vec3(0.5, 0.52, 0.62) * flash * 0.35;  // le ciel tout entier s'illumine
    }

    // Harmattan : poussière en suspension, voile ocre surtout bas sur l'horizon.
    sky = mix(sky, vec3(0.86, 0.72, 0.55) * dot(pc.horizon.rgb, vec3(0.333)) * 1.2,
              haze * (0.3 + 0.5 * (1.0 - smoothstep(0.0, 0.45, h))));
    // Pluie : ciel gris et bas.
    sky = mix(sky, vec3(0.58, 0.6, 0.66) * dot(pc.horizon.rgb, vec3(0.333)) * 1.1, rain * 0.55);

    outColor = vec4(sky + dither(gl_FragCoord.xy), 1.0);
}
