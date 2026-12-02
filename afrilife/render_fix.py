"""Préparation des modèles glTF pour le pipeline de rendu actuel (shader automatique de Panda3D)."""
from panda3d.core import Texture, TextureStage


def prepare_model(model) -> None:
    """Rend les matériaux MPFB lisibles par le shader automatique.

    - matériaux mats (pas métalliques) ;
    - couleur de base PBR recopiée en couleur diffuse (lue par le shader automatique) ;
    - textures lues telles quelles (l'écran n'est pas en sRGB) ;
    - cartes de relief désactivées (mal gérées par le shader automatique).
    """
    for material in model.findAllMaterials():
        material.setMetallic(0.0)
        material.setRoughness(0.85)
        if material.hasBaseColor():
            material.setDiffuse(material.getBaseColor())
            material.setAmbient(material.getBaseColor())
    for tex in model.findAllTextures():
        if tex.getFormat() == Texture.F_srgb:
            tex.setFormat(Texture.F_rgb)
        elif tex.getFormat() == Texture.F_srgb_alpha:
            tex.setFormat(Texture.F_rgba)
    for geom in model.findAllMatches("**/+GeomNode"):
        for stage in geom.findAllTextureStages():
            if stage.getMode() == TextureStage.M_normal:
                geom.setTextureOff(stage, 1)
