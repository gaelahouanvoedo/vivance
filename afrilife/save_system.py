"""Création, lecture et suppression des parties sauvegardées (JSON dans saves/)."""
import json
import re
import uuid
from datetime import datetime
from pathlib import Path

from afrilife.config import SAVES_DIR

SAVE_VERSION = 1
STARTING_MONEY = 20_000


def _now() -> str:
    return datetime.now().isoformat(timespec="seconds")


def _slug(name: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-") or "famille"


def list_saves() -> list[dict]:
    """Toutes les parties valides, de la plus récente à la plus ancienne."""
    if not SAVES_DIR.exists():
        return []
    saves = []
    for path in SAVES_DIR.glob("*.json"):
        try:
            data = json.loads(path.read_text("utf-8"))
        except (OSError, json.JSONDecodeError):
            continue  # fichier corrompu : on l'ignore
        data["_path"] = str(path)
        saves.append(data)
    return sorted(saves, key=lambda d: d.get("updated_at", ""), reverse=True)


def create_save(family_name: str, members: list[dict] | None = None) -> dict:
    SAVES_DIR.mkdir(parents=True, exist_ok=True)
    save_id = uuid.uuid4().hex[:8]
    data = {
        "version": SAVE_VERSION,
        "id": save_id,
        "family_name": family_name,
        "created_at": _now(),
        "day": 1,
        "money": STARTING_MONEY,
        "sims": members or [],
        "_path": str(SAVES_DIR / f"{_slug(family_name)}-{save_id}.json"),
    }
    write_save(data)
    return data


def write_save(data: dict) -> None:
    """Écriture atomique : on écrit un fichier temporaire puis on le renomme."""
    data["updated_at"] = _now()
    path = Path(data["_path"])
    payload = {k: v for k, v in data.items() if not k.startswith("_")}
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(payload, ensure_ascii=False, indent=2), "utf-8")
    tmp.replace(path)


def delete_save(data: dict) -> None:
    Path(data["_path"]).unlink(missing_ok=True)
