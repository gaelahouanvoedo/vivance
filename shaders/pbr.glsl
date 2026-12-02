// Matières physiques (PBR) du décor : rugosité et métal de chaque genre de surface, reflets GGX du soleil et des
// lampes (Fresnel de Schlick), reflet de l'environnement d'autant plus net que la matière est lisse. Inclus par
// mesh.frag (modèles) et color.frag (décor du moteur : sols, murs, terrain) après la déclaration de « scene ».
// Personnages (40 à 45), véhicules (50 à 54) et eau gardent leur propre rendu (shadeCharacter, shadeVehicle, shadeWater).

// x : rugosité (0 miroir, 1 tout à fait mat) ; y : métal (0 diélectrique, 1 métal). Rugosité 1 : pas de reflet.
vec2 surfacePbr(float kind) {
    if (kind > 10.5 && kind < 11.5) return vec2(0.95, 0.0);   // sable sec
    if (kind > 11.5 && kind < 12.5) return vec2(0.55, 0.0);   // sable mouillé (son éclat : wetSand)
    if (kind > 12.5 && kind < 14.5) return vec2(0.8, 0.0);    // roche, roche moussue
    if (kind > 14.5 && kind < 15.5) return vec2(0.95, 0.0);   // gazon
    if (kind > 15.5 && kind < 16.5) return vec2(0.85, 0.0);   // enrobé
    if (kind > 16.5 && kind < 18.5) return vec2(0.8, 0.0);    // trottoir, bordure
    if (kind > 18.5 && kind < 19.5) return vec2(0.7, 0.0);    // marquage (peinture routière)
    if (kind > 19.5 && kind < 20.5) return vec2(0.92, 0.0);   // enduit
    if (kind > 20.5 && kind < 21.5) return vec2(0.85, 0.0);   // brique
    if (kind > 21.5 && kind < 22.5) return vec2(0.8, 0.0);    // pierre
    if (kind > 22.5 && kind < 23.5) return vec2(0.5, 0.7);    // tôle (zinc, parfois peinte)
    if (kind > 23.5 && kind < 24.5) return vec2(0.6, 0.0);    // tuiles vernissées
    if (kind > 24.5 && kind < 25.5) return vec2(0.35, 0.0);   // parquet vitrifié
    if (kind > 25.5 && kind < 26.5) return vec2(0.16, 0.0);   // carrelage émaillé
    if (kind > 26.5 && kind < 27.5) return vec2(1.0, 0.0);    // moquette
    if (kind > 27.5 && kind < 28.5) return vec2(0.3, 0.0);    // béton ciré
    if (kind > 28.5 && kind < 29.5) return vec2(0.45, 0.0);   // bois verni
    if (kind > 29.5 && kind < 30.5) return vec2(0.95, 0.0);   // tissu
    if (kind > 30.5 && kind < 31.5) return vec2(0.25, 0.0);   // laque
    if (kind > 31.5 && kind < 32.5) return vec2(0.3, 1.0);    // métal (inox, laiton, fonte peinte : métal)
    if (kind > 32.5 && kind < 33.5) return vec2(0.1, 0.0);    // céramique (sanitaires, vaisselle)
    if (kind > 33.5 && kind < 34.5) return vec2(0.88, 0.0);   // enduit peint des murs
    return vec2(1.0, 0.0);
}

// Distribution GGX et visibilité de Smith (sans Fresnel), cosinus compris.
float pbrGgx(vec3 n, vec3 v, vec3 l, float roughness) {
    vec3 h = normalize(v + l);
    float ndl = max(dot(n, l), 0.0);
    float ndv = max(dot(n, v), 1e-3);
    float ndh = max(dot(n, h), 0.0);
    float a = max(roughness * roughness, 0.002);
    float a2 = a * a;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    float k = a * 0.5;
    return a2 / (3.14159 * d * d) * 0.25 / ((ndl * (1.0 - k) + k) * (ndv * (1.0 - k) + k)) * ndl;
}

vec3 pbrFresnel(vec3 f0, float cosTheta) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosTheta, 0.0, 1.0), 5.0);
}

// Reflet de l'environnement (ciel au-dessus de l'horizon, sol en dessous, ligne d'horizon nette) ; suit la lumière du
// jour. Sert aux véhicules, aux flaques et aux matières lisses.
vec3 environment(vec3 r) {
    // Ville et terrain : le ciel de l'heure (harmoniques sphériques de Stage3D, ramenées à une luminance de ciel ; le
    // sol, plus sombre, sous l'horizon) ; reflets flous, mais aux bonnes couleurs du matin, du soir et de la nuit.
    if (hasSkyIrradiance()) {
        vec3 e = skyIrradiance(r) * 2.0;
        return mix(e * 0.6, e, smoothstep(-0.03, 0.03, r.y));
    }
    float daylight = clamp(dot(scene.keyColor.rgb, vec3(0.3333)), 0.15, 1.2);
    vec3 sky = mix(vec3(0.86, 0.89, 0.92), vec3(0.55, 0.72, 0.93), clamp(r.y * 1.6, 0.0, 1.0));
    vec3 ground = mix(vec3(0.5, 0.47, 0.43), vec3(0.62, 0.6, 0.56), clamp(-r.y * 2.0, 0.0, 1.0));
    return mix(ground, sky, smoothstep(-0.03, 0.03, r.y)) * daylight;
}

// Applique la matière physique : color = couleur déjà éclairée (diffus), albedo = couleur de la matière, sun = part du
// soleil (ombres comprises), lampShade(i) appliqué par l'appelant n'est pas connu ici : les lampes reflètent sans ombre.
// wet (0 à 1) : surface mouillée, plus lisse.
vec3 applyPbr(vec3 color, vec3 albedo, vec3 n, vec3 v, vec3 P, float kind, float sun, float wet) {
    vec2 pbr = surfacePbr(kind);
    float rough = mix(pbr.x, 0.1, clamp(wet, 0.0, 1.0));
    if (rough > 0.985) return color;
    float metal = pbr.y;
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    color *= 1.0 - metal * 0.85;   // un métal ne diffuse presque pas : sa couleur vient de ses reflets
    vec3 l = -scene.keyDirection.xyz;
    vec3 spec = scene.keyColor.rgb * pbrGgx(n, v, l, rough) * pbrFresnel(f0, dot(v, normalize(v + l))) * sun;
    int count = int(scene.lightCount.x);
    for (int i = 0; i < count; ++i) {
        vec3 d = scene.lightPosition[i].xyz - P;
        float att = clamp(1.0 - dot(d, d) / (scene.lightPosition[i].w * scene.lightPosition[i].w), 0.0, 1.0);
        vec3 ld = normalize(d);
        spec += scene.lightColor[i].rgb * att * att * pbrGgx(n, v, ld, rough) * pbrFresnel(f0, dot(v, normalize(v + ld)));
    }
    color += min(spec, vec3(6.0));
    // Reflet de l'environnement : net et fort pour une matière lisse, effacé pour une matière rugueuse.
    float smooth01 = 1.0 - rough;
    vec3 fenv = f0 + (max(vec3(smooth01), f0) - f0) * pow(1.0 - max(dot(n, v), 0.0), 5.0);
    color += environment(reflect(-v, n)) * fenv * smooth01 * smooth01 * 0.6;
    return color;
}
