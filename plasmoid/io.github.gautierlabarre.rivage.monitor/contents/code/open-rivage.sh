#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

# Opens Rivage; if it is already running, brings its window to the front (through KWin, without a second launch).
# RIVAGE_OPEN_DRY=1: print what would be done, without launching anything.

# The executable: the one in PATH, otherwise the usual install locations (plasmashell does not always
# have ~/.local/bin in its PATH)
BIN="$(command -v rivage 2> /dev/null)"
if [ -z "$BIN" ]; then
    for candidate in "$HOME/.local/bin/rivage" /usr/local/bin/rivage /usr/bin/rivage; do
        [ -x "$candidate" ] && { BIN="$candidate"; break; }
    done
fi

if pgrep -x rivage > /dev/null; then
    # Window whose title is exactly "Rivage" (the KWin runner also returns other windows)
    id=$(qdbus6 --literal org.kde.KWin /WindowsRunner org.kde.krunner1.Match Rivage 2> /dev/null \
         | grep -oE '"0_\{[0-9a-f-]+\}", "Rivage", "[^"]*"' | head -1 | cut -d'"' -f2)
    if [ -n "$id" ]; then
        [ -n "$RIVAGE_OPEN_DRY" ] && { echo "activate window $id"; exit 0; }
        exec qdbus6 org.kde.KWin /WindowsRunner org.kde.krunner1.Run "$id" ""
    fi
    [ -n "$RIVAGE_OPEN_DRY" ] && echo "Rivage is running, window not found: nothing to do"
    exit 0
fi

[ -n "$RIVAGE_OPEN_DRY" ] && { echo "launch ${BIN:-<rivage not found>}"; exit 0; }
[ -n "$BIN" ] || exit 1
# Outside the Plasma process: if plasmashell restarts, Rivage stays open
exec systemd-run --user --quiet --collect --property=Slice=app.slice -- "$BIN"
