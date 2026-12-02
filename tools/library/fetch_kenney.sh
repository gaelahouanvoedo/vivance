#!/usr/bin/env bash
# Télécharge les packs 3D de Kenney (licence CC0 : libres, y compris dans un jeu commercial) dans
# assets/source/library/kenney/<pack>/ : bibliothèque d'objets pour meubler les maisons et les lieux.
# Usage : tools/library/fetch_kenney.sh [pack ...]   (sans argument : la liste ci-dessous)
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/assets/source/library/kenney"
UA="Mozilla/5.0 (Windows NT 10.0; Win64; x64)"
PACKS=("$@")
if [ ${#PACKS[@]} -eq 0 ]; then
  PACKS=(furniture-kit food-kit city-kit-commercial city-kit-suburban city-kit-roads car-kit nature-kit
         holiday-kit survival-kit mini-market fantasy-town-kit pirate-kit restaurant-kit kitchen-kit
         minigolf-kit train-kit graveyard-kit castle-kit tower-defense-kit space-kit platformer-kit
         building-kit modular-buildings city-kit-industrial retro-urban-kit mini-arena mini-characters
         toy-car-kit watercraft-kit blaster-kit prototype-kit conveyor-kit)
fi
mkdir -p "$OUT"
JAR="$(mktemp)"
for pack in "${PACKS[@]}"; do
  if [ -d "$OUT/$pack" ] && [ -n "$(ls -A "$OUT/$pack" 2>/dev/null)" ]; then echo "= $pack (déjà là)"; continue; fi
  page="$(curl -sL -A "$UA" -c "$JAR" -b "$JAR" "https://kenney.nl/assets/$pack")"
  id="$(printf '%s' "$page" | grep -o "data-download-id=['\"][^'\"]*['\"]" | head -1 | sed -E "s/.*=['\"]([^'\"]*)['\"]/\1/")"
  if [ -z "$id" ]; then echo "! $pack : introuvable"; continue; fi
  url="$(curl -sL -A "$UA" -c "$JAR" -b "$JAR" -H "Referer: https://kenney.nl/assets/$pack" "https://kenney.nl/download-link/$id" \
         | sed -E 's/.*"url":"([^"]*)".*/\1/; s#\\/#/#g')"
  case "$url" in http*) ;; *) echo "! $pack : lien refusé"; continue ;; esac
  zip="$OUT/$pack.zip"
  if curl -sL -A "$UA" -o "$zip" "$url" && unzip -q -o "$zip" -d "$OUT/$pack"; then
    rm -f "$zip"; echo "+ $pack"
  else
    echo "! $pack : échec du téléchargement"; rm -rf "$zip" "$OUT/$pack"
  fi
  sleep 1
done
rm -f "$JAR"
