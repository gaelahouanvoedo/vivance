"""Ne reconstruit que les lieux détaillés de la ville (plage, parc, terrains de foot et de basket) : quelques secondes.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
Pour toute la ville (mer, forêt, routes, éclairage, véhicules, animaux...), lancer build_city.py.
"""
import importlib
import sys

TOOLS = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa\tools\blender"
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)

import build_city  # noqa: E402

importlib.reload(build_city)
build_city.main(sections=("lieux",))
