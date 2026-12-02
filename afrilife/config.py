from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA_DIR = ROOT / "data"
TUNING_DIR = DATA_DIR / "tuning"
SAVES_DIR = ROOT / "saves"
ASSETS_DIR = ROOT / "assets"
MODELS_DIR = ASSETS_DIR / "models"
FONTS_DIR = ASSETS_DIR / "fonts"

TITLE = "AfriLife"
VERSION = "0.3.0"
WIDTH, HEIGHT = 1280, 720

HERO_MODEL = MODELS_DIR / "ama.glb"
