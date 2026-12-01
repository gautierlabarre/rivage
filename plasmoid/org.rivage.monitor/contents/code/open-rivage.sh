#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

# Ouvre Rivage ; s'il tourne déjà, ramène sa fenêtre au premier plan (via KWin, sans second lancement).
# RIVAGE_OPEN_DRY=1 : affiche ce qui serait fait, sans rien lancer.

# L'exécutable : celui du PATH, sinon les emplacements d'installation usuels (plasmashell n'a pas toujours
# ~/.local/bin dans son PATH)
BIN="$(command -v rivage 2> /dev/null)"
if [ -z "$BIN" ]; then
    for candidate in "$HOME/.local/bin/rivage" /usr/local/bin/rivage /usr/bin/rivage; do
        [ -x "$candidate" ] && { BIN="$candidate"; break; }
    done
fi

if pgrep -x rivage > /dev/null; then
    # Fenêtre dont le titre est exactement « Rivage » (le lanceur de KWin renvoie aussi d'autres fenêtres)
    id=$(qdbus6 --literal org.kde.KWin /WindowsRunner org.kde.krunner1.Match Rivage 2> /dev/null \
         | grep -oE '"0_\{[0-9a-f-]+\}", "Rivage", "[^"]*"' | head -1 | cut -d'"' -f2)
    if [ -n "$id" ]; then
        [ -n "$RIVAGE_OPEN_DRY" ] && { echo "activer la fenêtre $id"; exit 0; }
        exec qdbus6 org.kde.KWin /WindowsRunner org.kde.krunner1.Run "$id" ""
    fi
    [ -n "$RIVAGE_OPEN_DRY" ] && echo "Rivage tourne, fenêtre introuvable : rien à faire"
    exit 0
fi

[ -n "$RIVAGE_OPEN_DRY" ] && { echo "lancer ${BIN:-<rivage introuvable>}"; exit 0; }
[ -n "$BIN" ] || exit 1
# Hors du processus de Plasma : si plasmashell redémarre, Rivage reste ouvert
exec systemd-run --user --quiet --collect --property=Slice=app.slice -- "$BIN"
