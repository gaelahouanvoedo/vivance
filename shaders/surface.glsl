// Détail procédural des surfaces du décor, partagé par mesh.frag (modèles glTF) et color.frag (sol du quartier) :
// bruits, gazon, enrobé, dalles de trottoir, bordures, marquage. Tout est calculé en coordonnées du monde (mètres) :
// aucune texture, aucun raccord visible, même sur les très grandes surfaces.
// Genres de surface (MeshPush::surface.z, ColorPush params.y) : 15 gazon, 16 enrobé, 17 trottoir, 18 bordure,
// 19 marquage, 20 enduit, 21 brique, 22 pierre, 23 tôle, 24 tuiles, 25 parquet, 26 carrelage, 27 moquette, 28 béton
// ciré, 29 bois, 30 tissu, 31 laque, 32 métal, 33 céramique ; 1 à 3 eau, 11 à 14 sable et roches (mesh.frag).

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), u.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

float hash3(vec3 p) {
    return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}

float noise3(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float a = mix(mix(hash3(i), hash3(i + vec3(1, 0, 0)), u.x), mix(hash3(i + vec3(0, 1, 0)), hash3(i + vec3(1, 1, 0)), u.x), u.y);
    float b = mix(mix(hash3(i + vec3(0, 0, 1)), hash3(i + vec3(1, 0, 1)), u.x),
                  mix(hash3(i + vec3(0, 1, 1)), hash3(i + vec3(1, 1, 1)), u.x), u.y);
    return mix(a, b, u.z);
}

float fbm2(vec2 p) {
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i) {
        s += a * noise(p);
        p = p * 2.03 + vec2(17.1, 9.3);
        a *= 0.5;
    }
    return s;
}

float fbm3(vec3 p) {
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i) {
        s += a * noise3(p);
        p = p * 2.07 + vec3(11.3, 5.7, 3.1);
        a *= 0.5;
    }
    return s;
}

// Part du détail fin encore visible à cette distance (0 de loin : pas de scintillement des petits motifs).
float fineDetail(vec2 p, float size) {
    float footprint = length(fwidth(p));
    return 1.0 - smoothstep(size * 0.25, size * 1.5, footprint);
}

// Gazon : zones plus sèches (jaunies) ou plus drues (vert profond), touffes, brins, quelques fleurs (trèfle, pâquerettes).
vec3 grassAlbedo(vec3 albedo, vec2 p) {
    float region = fbm2(p * 0.045);
    vec3 dry = albedo * vec3(1.1, 1.04, 0.78);
    vec3 lush = albedo * vec3(0.82, 0.95, 0.84);
    albedo = mix(dry, lush, smoothstep(0.3, 0.7, region));
    albedo *= 0.9 + 0.2 * fbm2(p * 0.5);                       // touffes
    float fine = fineDetail(p, 0.05);
    float blades = noise(p * vec2(38.0, 31.0)) * 0.6 + noise(p * vec2(83.0, 97.0)) * 0.4;
    albedo *= mix(1.0, 0.82 + 0.34 * blades, fine);            // brins (ombres entre les brins)
    float flower = hash(floor(p * 9.0));
    if (flower > 0.996 && fine > 0.3) {
        albedo = mix(albedo, hash(floor(p * 9.0) + 3.1) > 0.5 ? vec3(0.97, 0.95, 0.9) : vec3(0.98, 0.86, 0.38), fine * 0.8);
    }
    return albedo;
}

// Enrobé : granulats clairs et sombres, zones de bitume plus foncées, taches, fines fissures, rustines.
vec3 asphaltAlbedo(vec3 albedo, vec2 p) {
    float fine = fineDetail(p, 0.03);
    float grains = noise(p * 70.0) - 0.5 + (noise(p * 143.0) - 0.5) * 0.6;
    albedo *= 0.94 + 0.14 * fbm2(p * 0.18);
    albedo *= 1.0 + grains * 0.22 * fine;
    float stain = smoothstep(0.62, 0.75, fbm2(p * 0.35 + 21.0));
    albedo *= 1.0 - 0.12 * stain;
    float crackZone = smoothstep(0.55, 0.7, fbm2(p * 0.08 + 5.0));
    float crack = 1.0 - smoothstep(0.0, 0.02, abs(noise(p * 1.3) - 0.5));
    albedo *= 1.0 - 0.3 * crack * crackZone * fineDetail(p, 0.15);
    vec2 cell = floor(p / 3.5);
    if (hash(cell) > 0.93) {                                   // rustine rectangulaire (enrobé plus récent)
        vec2 local = fract(p / 3.5);
        float inside = step(0.2, local.x) * step(local.x, 0.75) * step(0.3, local.y) * step(local.y, 0.8);
        albedo *= 1.0 - 0.1 * inside;
    }
    return albedo;
}

// Trottoir : dalles de 60 cm aux joints marqués, teinte propre à chaque dalle, grain.
vec3 pavingAlbedo(vec3 albedo, vec2 p) {
    vec2 q = p / 0.6;
    vec2 cell = floor(q);
    vec2 f = abs(fract(q) - 0.5);
    float joint = smoothstep(0.455, 0.49, max(f.x, f.y)) * fineDetail(p, 0.1);
    albedo *= 0.94 + 0.1 * hash(cell);
    albedo *= 1.0 + (noise(p * 60.0) - 0.5) * 0.12 * fineDetail(p, 0.03);
    albedo *= 0.93 + 0.1 * fbm2(p * 0.25);
    return mix(albedo, albedo * 0.72, joint);
}

// Bordures : béton au grain fin, salissures.
vec3 kerbAlbedo(vec3 albedo, vec2 p) {
    albedo *= 1.0 + (noise(p * 50.0) - 0.5) * 0.12 * fineDetail(p, 0.04);
    return albedo * (0.92 + 0.1 * fbm2(p * 0.6));
}

// Marquage : peinture usée par le passage des roues (le gris de la chaussée réapparaît par endroits).
vec3 markingAlbedo(vec3 albedo, vec2 p) {
    float wear = smoothstep(0.55, 0.8, fbm2(p * 2.2) + (noise(p * 40.0) - 0.5) * 0.3 * fineDetail(p, 0.05));
    return mix(albedo, albedo * vec3(0.78, 0.76, 0.75), wear * 0.7);
}

// ------------------------------------------------------------------------------------------------- murs, toits
// Genres 20 enduit, 21 brique, 22 pierre, 23 tôle, 24 tuiles (mesh.frag). Les joints, rangs de tuiles et pierres
// taillées sont modélisés dans Blender : ici seulement la matière (teinte, grain, salissures, relief fin).

// Repère d'un pan de toit : t descend la pente, u la traverse (toit plat : axes du monde).
void roofFrame(vec3 n, out vec3 t, out vec3 u) {
    vec3 down = vec3(0.0, -1.0, 0.0) - n * dot(vec3(0.0, -1.0, 0.0), n);
    t = length(down) > 0.05 ? normalize(down) : vec3(0.0, 0.0, 1.0);
    u = normalize(cross(n, t));
}

void wallDetail(inout vec3 albedo, inout vec3 n, vec3 P, float kind) {
    float fine = 1.0 - smoothstep(0.004, 0.03, length(fwidth(P)));
    float grain = noise3(P * 36.0) - 0.5;
    if (kind < 20.5) {                                         // enduit (crépi, peinture)
        albedo *= 0.95 + 0.1 * fbm3(P * 0.7);
        albedo *= 1.0 + grain * 0.02 * fine + (noise3(P * vec3(2.5, 4.0, 2.5)) - 0.5) * 0.015;
        // Pas de coulures verticales : ce genre sert aussi aux murs intérieurs (rendu propre façon Sims 4, choix du joueur).
        albedo *= mix(0.88, 1.0, smoothstep(0.0, 0.45, P.y));  // pied éclaboussé
    } else if (kind < 21.5) {                                  // brique : terre cuite
        albedo *= 0.88 + 0.24 * fbm3(P * 1.8);
        albedo *= 1.0 - 0.15 * smoothstep(0.7, 0.8, noise3(P * 6.0));
        albedo *= 1.0 + grain * 0.05 * fine;
    } else if (kind < 22.5) {                                  // pierre : mouchetures, veines
        albedo *= 0.9 + 0.2 * fbm3(P * 2.5) + (noise3(P * 40.0) - 0.5) * 0.05 * fine;
        float vein = 1.0 - smoothstep(0.0, 0.03, abs(noise3(P * 1.7 + 4.0) - 0.5));
        albedo *= 1.0 - 0.12 * vein;
    } else {                                                   // toits : repère de la pente
        vec3 t;
        vec3 u;
        roofFrame(n, t, u);
        float across = dot(P, u);
        float along = dot(P, t);
        if (kind < 23.5) {                                     // tôle ondulée
            float wave = 6.2832 / 0.19;
            float rib = fineDetail(vec2(across, along), 0.05);
            albedo *= 1.0 + 0.07 * sin(across * wave) * rib;
            n = normalize(n + u * cos(across * wave) * 0.28 * rib);
            float rust = smoothstep(0.6, 0.85, noise(vec2(across * 1.5, along * 0.25)) * (0.7 + 0.3 * fbm3(P * 0.6)));
            albedo = mix(albedo, albedo * vec3(1.06, 0.8, 0.6), rust * 0.3);
            albedo *= 0.94 + 0.1 * fbm3(P * 0.9);
        } else {                                               // tuiles de terre cuite
            // Pas de taches de lichen : leurs plaques claires à bord net passaient pour de l'eau sur les tuiles
            // (retour du joueur, 1er décembre 2026). Restent les nuances de cuisson et un léger encrassement des rangs.
            albedo *= 0.9 + 0.18 * fbm3(P * 0.9) + grain * 0.03 * fine;
            albedo *= 1.0 - 0.08 * smoothstep(0.6, 0.9, noise(vec2(across * 5.0, along * 0.4)));
        }
    }
}

// ------------------------------------------------------------------------------------------------- intérieurs
// Sols : 25 parquet, 26 carrelage, 27 moquette, 28 béton ciré. joints : dessiner joints et bouts de lames (sols du
// moteur, color.frag : seules les couleurs des lames et carreaux y sont posées) ; les lieux modélisés ont les leurs.
vec3 floorAlbedo(vec3 albedo, vec2 p, float kind, bool joints) {
    float fine = fineDetail(p, 0.02);
    if (kind < 25.5) {                                         // parquet : lames dans le sens X
        float rings = sin(p.y * 90.0 + fbm2(vec2(p.x * 0.6, p.y * 6.0)) * 12.0);
        albedo *= 0.93 + 0.06 * rings * fine + 0.14 * (fbm2(vec2(p.x * 1.1, p.y * 18.0)) - 0.5);
        if (hash(floor(p * vec2(1.2, 4.0))) > 0.97) {         // nœud du bois
            vec2 c = (floor(p * vec2(1.2, 4.0)) + 0.5) / vec2(1.2, 4.0);
            albedo *= 1.0 - 0.25 * smoothstep(0.05, 0.0, length((p - c) * vec2(1.0, 2.5)));
        }
        if (joints) {
            // Lames de 25 cm × 1,3 m, joints décalés d'un rang à l'autre ; chaque lame a sa nuance (vrai parquet).
            float row = floor(p.y / 0.25);
            float shifted = p.x + hash(vec2(row, 7.0)) * 1.3;
            float plank = floor(shifted / 1.3);
            float end = fract(shifted / 1.3) * 1.3;
            albedo *= 0.9 + 0.18 * hash(vec2(row * 3.1, plank + 11.0));
            float seam = max(1.0 - smoothstep(0.0, 0.008, end), 1.0 - smoothstep(0.0, 0.006, fract(p.y / 0.25) * 0.25));
            albedo *= 1.0 - 0.3 * seam * fine;
        }
    } else if (kind < 26.5) {                                  // carrelage émaillé
        albedo *= 0.97 + 0.06 * fbm2(p * 1.5) + (noise(p * 70.0) - 0.5) * 0.01 * fine;
        if (joints) {
            albedo *= 0.975 + 0.05 * hash(floor(p / 0.5) + 3.0);  // chaque carreau a sa nuance de cuisson
            vec2 f = abs(fract(p / 0.5) - 0.5);
            float grout = smoothstep(0.47, 0.49, max(f.x, f.y)) * fineDetail(p, 0.05);
            albedo = mix(albedo, vec3(0.78, 0.76, 0.74) * dot(albedo, vec3(0.333)) * 1.05, grout * 0.8);
        }
    } else if (kind < 27.5) {                                  // moquette : fibres
        albedo *= 0.93 + 0.08 * fbm2(p * 3.0) + (noise(p * 120.0) - 0.5) * 0.03 * fine;
    } else {                                                   // béton ciré : nuages de taloche, pores
        albedo *= 0.92 + 0.12 * fbm2(p * 0.8) + 0.05 * fbm2(p * 3.5);
        albedo *= 1.0 - 0.02 * step(0.985, hash(floor(p * 140.0))) * fine;
    }
    return albedo;
}

// Meubles : 29 bois, 30 tissu, 31 peint (laqué), 32 métal brossé, 33 céramique. Les meubles tournent par quarts de
// tour : le fil du bois suit l'axe X sur les dessus, la verticale sur les façades.
void furnitureDetail(inout vec3 albedo, vec3 n, vec3 P, float kind) {
    float fine = 1.0 - smoothstep(0.002, 0.015, length(fwidth(P)));
    vec3 a = abs(n);
    float along = a.y > 0.7 ? P.x : P.y;
    float across = a.y > 0.7 ? P.z : (a.x > a.z ? P.z : P.x);
    if (kind < 29.5) {                                         // bois : cernes, fil, veinage
        float rings = sin(across * 60.0 + fbm2(vec2(along * 0.7, across * 5.0)) * 8.0);
        albedo *= 0.92 + 0.07 * rings * fine + 0.14 * (fbm2(vec2(along * 1.2, across * 20.0)) - 0.5);
    } else if (kind < 30.5) {                                  // tissu : trame, duvet, plis
        float weave = sin(along * 520.0) * sin(across * 520.0);
        albedo *= 1.0 + weave * 0.015 * fine + (noise3(P * 90.0) - 0.5) * 0.02 * fine;
        albedo *= 0.95 + 0.08 * fbm3(P * 2.0);
    } else if (kind < 31.5) {                                  // peinture laquée
        albedo *= 1.0 + (noise3(P * 25.0) - 0.5) * 0.03 + (fbm3(P * 1.5) - 0.5) * 0.04;
    } else if (kind < 32.5) {                                  // métal brossé
        albedo *= 0.985 + 0.03 * noise(vec2(along * 3.0, across * 260.0)) * fine;
    } else {                                                   // céramique, porcelaine
        albedo *= 0.98 + 0.04 * fbm3(P * 3.0);
    }
}

// Murs du moteur (genre 34) : enduit peint d'intérieur, en coordonnées du monde sur les trois axes (murs dans les
// deux sens) : légères nuances et grain fin de l'enduit, sans rayures ; dessus des murs : idem.
vec3 paintedWallAlbedo(vec3 albedo, vec3 P) {
    float fine = 1.0 - smoothstep(0.004, 0.03, length(fwidth(P)));
    albedo *= 0.96 + 0.07 * fbm3(P * 0.9);
    albedo *= 1.0 + (noise3(P * 40.0) - 0.5) * 0.012 * fine;
    // Pas de traces de rouleau : elles dessinaient des rayures verticales (rendu propre façon Sims 4).
    return albedo;
}

// ------------------------------------------------------------------------------------------------- pluie
// Sols et matières dehors après la pluie (SceneUniforms lightCount.z : humidité 0 à 1, lightCount.w : pluie en ce
// moment) : les matières poreuses foncent et brillent, des flaques se forment sur la chaussée et les trottoirs,
// la pluie y dessine des ronds. porosity : 0 = ne se mouille pas (intérieurs, vitres...).
float wetPorosity(float kind) {
    if (kind > 10.5 && kind < 11.5) return 0.45;   // sable
    if (kind > 12.5 && kind < 14.5) return 0.5;    // roches
    if (kind > 14.5 && kind < 15.5) return 0.25;   // gazon (fonce sans briller)
    if (kind > 15.5 && kind < 16.5) return 0.75;   // enrobé
    if (kind > 16.5 && kind < 18.5) return 0.6;    // trottoir, bordures
    if (kind > 18.5 && kind < 19.5) return 0.3;    // marquage
    if (kind > 22.5 && kind < 23.5) return 0.15;   // tôle
    if (kind > 23.5 && kind < 24.5) return 0.5;    // tuiles
    return 0.0;
}

// Ronds de gouttes : une goutte par case de 50 cm, à son rythme ; renvoie la pente du rond (normale perturbée).
vec2 rainRipples(vec2 p, float time) {
    vec2 cell = floor(p * 2.0);
    vec2 local = fract(p * 2.0) - 0.5 - (vec2(hash(cell + 1.3), hash(cell + 7.1)) - 0.5) * 0.5;
    float age = fract(time * 1.3 + hash(cell) * 7.0);
    float d = length(local);
    float ring = exp(-pow((d - age * 0.45) * 38.0, 2.0)) * (1.0 - age);
    return d > 1e-4 ? local / d * ring : vec2(0.0);
}

// Applique l'humidité : albedo assombri, brillance (renvoyée), part de flaque (renvoyée), normale des ronds.
void wetSurface(inout vec3 albedo, inout vec3 n, out float wetGloss, out float puddle, vec3 P, vec3 nGeo, float kind,
                float wet, float rain, float time) {
    wetGloss = 0.0;
    puddle = 0.0;
    float porosity = wetPorosity(kind);
    if (wet < 0.01 || porosity <= 0.0 || nGeo.y < 0.3) return;     // murs verticaux : à l'abri sous les débords
    albedo *= mix(1.0, 0.58, wet * porosity);
    bool grass = kind > 14.5 && kind < 15.5;
    wetGloss = grass ? 0.0 : wet * (0.35 + 0.35 * porosity);
    bool paved = kind > 15.5 && kind < 19.5;
    if (paved && nGeo.y > 0.95) {
        float field = fbm2(P.xz * 0.22 + 3.0);
        puddle = smoothstep(0.58, 0.66, field) * smoothstep(0.3, 0.9, wet);
        albedo *= 1.0 - 0.35 * puddle;
        // Flaque qui sèche : elle rétrécit (le seuil monte) et laisse une auréole plus sombre sur son ancien bord.
        if (rain < 0.01) {
            float edge = smoothstep(0.54, 0.58, field) * (1.0 - smoothstep(0.58, 0.62, field));
            albedo *= 1.0 - 0.12 * edge * smoothstep(0.05, 0.4, wet) * (1.0 - smoothstep(0.6, 0.95, wet));
        }
    }
    if (rain > 0.01 && !grass) {
        vec2 ripple = rainRipples(P.xz, time) * rain * (0.25 + 0.75 * puddle) * fineDetail(P.xz, 0.04);
        n = normalize(n + vec3(ripple.x, 0.0, ripple.y) * 0.8);
    }
}

vec3 groundAlbedo(vec3 albedo, vec2 p, float kind) {
    if (kind > 14.5 && kind < 15.5) return grassAlbedo(albedo, p);
    if (kind > 15.5 && kind < 16.5) return asphaltAlbedo(albedo, p);
    if (kind > 16.5 && kind < 17.5) return pavingAlbedo(albedo, p);
    if (kind > 17.5 && kind < 18.5) return kerbAlbedo(albedo, p);
    if (kind > 18.5 && kind < 19.5) return markingAlbedo(albedo, p);
    return albedo;
}
