#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 HomeKnob contributors
# SPDX-License-Identifier: Apache-2.0
#
# doc_shots.sh – Bildschirmfotos für die Doku (docs/img) mit dem Simulator im Demo-Modus.
# Erfundenes Haus, kein Netz, kein ioBroker.
#
#   cmake -S firmware/sim -B firmware/sim/build -G Ninja && cmake --build firmware/sim/build
#   bash firmware/tools/doc_shots.sh          (Umgebung: SIM=anderer Simulator, PYTHON=Python mit Pillow)
#
# Ergebnis: docs/img/<sprache>/[klassisch-|uebersicht-]<screen>.webp, rund ausgeschnitten mit durchsichtigen Ecken (passt zum
# hellen und dunklen Design von GitHub). Die Durchläufe laufen gleichzeitig (etwa 45 s). Nach Änderungen an der Oberfläche
# neu aufnehmen und die Bilder ansehen.
set -euo pipefail
FW="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$(dirname "$FW")"
SIM="${SIM:-$FW/sim/build/homeknob_sim}"
PY="${PYTHON:-$ROOT/.venv/bin/python}" # braucht Pillow
[[ -x "$PY" ]] || PY=python3
"$PY" -c 'import PIL' 2>/dev/null || { echo "Pillow fehlt: PYTHON=… mit Pillow angeben" >&2; exit 1; }
[[ -x "$SIM" ]] || { echo "Simulator fehlt: $SIM (siehe oben)" >&2; exit 1; }
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Ein Durchlauf: Sprache, Name (Vorsatz der Bilder, leer = keiner), Einstellungen, Schritte ($OUT = Zielordner);
# danach weitere Optionen für den Simulator
shots() {
    local lang=$1 out="$TMP/$1${2:+-$2}" set=$3 s=$4 demo=--hk-demo
    shift 4
    [[ $lang == en ]] && demo=--hk-demo-en
    mkdir -p "$out"
    printf 'language=%s\nbrightness=100\n%b' "$lang" "$set" > "$out/settings.ini"
    "$SIM" "$demo" "$@" --settings "$out/settings.ini" --do "${s//\$OUT/$out}" > "$out/log.txt" 2>&1 || {
        cat "$out/log.txt" >&2
        return 1
    }
}

# Zwischen zwei Schritten genug Pause: während eines Übergangs gehen Eingaben verloren
OPEN='tap 233 246; wait 1800'
BACK='key back; wait 1500'
LISTE="wait 5000; shot \$OUT/favoriten.png; $OPEN; shot \$OUT/licht.png; $BACK"
LISTE+="; turn 1; wait 1200; $OPEN; turn -4; wait 700; shot \$OUT/rollladen.png; wait 1500; $BACK"
LISTE+="; turn 1; wait 1200; $OPEN; shot \$OUT/heizung.png; $BACK"
LISTE+="; key left; wait 1800; shot \$OUT/raum.png; key left; wait 1800; key left; wait 1800; key left; wait 1800"
LISTE+="; $OPEN; shot \$OUT/energie.png; $BACK; key left; wait 1800; shot \$OUT/einstellungen.png"
LISTE+="; quit"

pids=()
for lang in de en; do
    shots "$lang" "" 'design=1\n' "$LISTE" & pids+=($!)
    shots "$lang" uebersicht 'design=1\nhk_fav_grid=1\n' 'wait 5000; shot $OUT/favoriten.png; quit' --hk-favs 9 & pids+=($!)
    shots "$lang" klassisch 'design=0\n' "wait 5000; shot \$OUT/favoriten.png; $OPEN; shot \$OUT/licht.png; quit" & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p" || { echo "Ein Durchlauf ist fehlgeschlagen" >&2; exit 1; }; done

# PNG → WebP mit rundem Ausschnitt; erst wenn alle Durchläufe fertig sind
"$PY" - "$TMP" "$ROOT/docs/img" <<'PY'
import sys
from pathlib import Path
from PIL import Image, ImageDraw
src, dst = map(Path, sys.argv[1:])
for f in sorted(src.glob("*/*.png")):
    im = Image.open(f).convert("RGB")
    big = Image.new("L", (im.width * 4, im.height * 4))
    ImageDraw.Draw(big).ellipse((4, 4, big.width - 5, big.height - 5), fill=255)
    im.putalpha(big.resize(im.size, Image.LANCZOS))
    lang, _, prefix = f.parent.name.partition("-")
    out = dst / lang / f"{prefix + '-' if prefix else ''}{f.stem}.webp"
    out.parent.mkdir(parents=True, exist_ok=True)
    im.save(out, quality=88, method=6)
PY
echo "Fertig: $ROOT/docs/img"
