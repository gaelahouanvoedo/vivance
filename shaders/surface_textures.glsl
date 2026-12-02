// Bibliothèque de matières du décor (textures scannées CC0, tools/library/fetch_surfaces.py) : murs, sols, chaussées,
// pelouses. Échantillonnée selon la position dans le monde, projetée sur les trois axes (« triplanar ») : aucune
// coordonnée de texture à préparer, les maisons et le décor du moteur l'ont tous, sans réexport.
// La couleur de la texture n'est qu'un DÉTAIL (luminance de moyenne 0,5) : la teinte reste celle du matériau.
// Le relief (carte de normales) est mélangé aux trois projections par la méthode « whiteout » (Ben Golus).
// À inclure après la déclaration de `scene`, de surfaceAlbedo et de surfaceNormal (ensemble 0, bindings 3 et 4).
#include "surface_library.glsl"

struct SurfaceLook {
    int layer;             // couche de la bibliothèque (-1 : aucune)
    float albedoStrength;  // part du détail de couleur (0 : aucune, 1 : scan entier)
    float normalStrength;  // force du relief
};

SurfaceLook surfaceLookOf(float kind) {
    int k = int(kind + 0.5);
    if (k == 34) return SurfaceLook(kSurface_plaster_interior, 0.7, 1.0);  // enduit peint des murs intérieurs
    if (k == 20) return SurfaceLook(kSurface_plaster_exterior, 0.35, 1.0);  // enduit des façades
    if (k == 28) return SurfaceLook(kSurface_concrete, 0.3, 0.4);          // béton ciré (lissé)
    if (k == 17 || k == 18) return SurfaceLook(kSurface_concrete, 0.6, 1.0);  // trottoirs, bordures
    if (k == 16) return SurfaceLook(kSurface_asphalt, 0.8, 1.0);           // enrobé
    if (k == 19) return SurfaceLook(kSurface_asphalt, 0.35, 1.0);          // marquage peint sur l'enrobé
    if (k == 15) return SurfaceLook(kSurface_grass, 0.8, 1.0);             // pelouse
    if (k == 25) return SurfaceLook(kSurface_wood, 0.75, 0.6);             // parquet (fil le long des lames, X)
    if (k == 26) return SurfaceLook(kSurface_plaster_interior, 0.25, 0.35);  // émail du carrelage
    if (k == 27) return SurfaceLook(kSurface_carpet, 0.7, 1.0);            // moquette
    return SurfaceLook(-1, 0.0, 0.0);
}

// Applique la matière : albedo multiplié par le détail, n perturbé par le relief. nGeo : normale de la géométrie
// (tournée vers la caméra), P : position dans le monde.
void applySurfaceLibrary(inout vec3 albedo, inout vec3 n, vec3 P, vec3 nGeo, float kind) {
    SurfaceLook look = surfaceLookOf(kind);
    if (look.layer < 0) return;
    float inv = 1.0 / kSurfaceSize[look.layer];
    float layer = float(look.layer);
    vec3 w = pow(abs(nGeo), vec3(4.0));
    w /= max(w.x + w.y + w.z, 1e-5);
    vec3 axisSign = vec3(nGeo.x < 0.0 ? -1.0 : 1.0, nGeo.y < 0.0 ? -1.0 : 1.0, nGeo.z < 0.0 ? -1.0 : 1.0);
    // Coordonnées : le haut de l'image (v décroissant) suit +Y sur les murs, +Z au sol (cartes au format OpenGL).
    vec2 uvX = vec2(P.z * axisSign.x, -P.y) * inv;
    vec2 uvY = vec2(P.x * axisSign.y, -P.z) * inv;
    vec2 uvZ = vec2(-P.x * axisSign.z, -P.y) * inv;
    // Relief atténué au loin (les mipmaps l'aplatissent déjà ; évite le fourmillement vu de haut).
    float dist = length(scene.cameraPosition.xyz - P);
    float strength = look.normalStrength * (1.0 - 0.75 * smoothstep(12.0, 60.0, dist));
    vec3 detail = vec3(0.0);
    vec3 nX = vec3(0.0);
    vec3 nY = vec3(0.0);
    vec3 nZ = vec3(0.0);
    if (w.x > 0.02) {
        detail += texture(surfaceAlbedo, vec3(uvX, layer)).rgb * w.x;
        vec3 t = texture(surfaceNormal, vec3(uvX, layer)).xyz * 2.0 - 1.0;
        t.xy *= strength;
        t.x *= axisSign.x;
        nX = vec3(t.xy + nGeo.zy, abs(t.z) * nGeo.x);
    }
    if (w.y > 0.02) {
        detail += texture(surfaceAlbedo, vec3(uvY, layer)).rgb * w.y;
        vec3 t = texture(surfaceNormal, vec3(uvY, layer)).xyz * 2.0 - 1.0;
        t.xy *= strength;
        t.x *= axisSign.y;
        nY = vec3(t.xy + nGeo.xz, abs(t.z) * nGeo.y);
    }
    if (w.z > 0.02) {
        detail += texture(surfaceAlbedo, vec3(uvZ, layer)).rgb * w.z;
        vec3 t = texture(surfaceNormal, vec3(uvZ, layer)).xyz * 2.0 - 1.0;
        t.xy *= strength;
        t.x *= -axisSign.z;
        nZ = vec3(t.xy + nGeo.xy, abs(t.z) * nGeo.z);
    }
    float total = (w.x > 0.02 ? w.x : 0.0) + (w.y > 0.02 ? w.y : 0.0) + (w.z > 0.02 ? w.z : 0.0);
    detail /= max(total, 1e-5);
    albedo *= mix(vec3(1.0), detail * 2.0, look.albedoStrength);
    vec3 relief = normalize(nX.zyx * w.x + nY.xzy * w.y + nZ.xyz * w.z);
    // Le relief s'ajoute aux détails déjà posés (procéduraux, carte du matériau) au lieu de les remplacer.
    n = normalize(n + relief - nGeo);
}
