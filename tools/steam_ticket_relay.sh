#!/bin/bash
# Multiplayer for a Steam game that checks a Steam login (Escape Simulator):
# passes tickets from the Steam client on this Mac to the game on the headset.
# Start it BEFORE the game and leave it running while playing.
#
#   tools/steam_ticket_relay.sh <device id> <bundle id> [--once]
#
# Installing a Steam game with AVP Play signs the Steam client out ("Session
# Replaced", from its ownership check): quit and reopen Steam afterwards.
#
# Needs Steam open and signed in to the account that owns the game, and a copy of
# Valve's libsteam_api.dylib: by default the one in the game's own Mac version
# (installed through Steam); STEAM_API_LIB=<path> names another.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
[ $# -ge 2 ] || { sed -n '2,13p' "$0"; exit 2; }
app="${STEAM_APP_ID:-1435790}"
lib="${STEAM_API_LIB:-$HOME/Library/Application Support/Steam/steamapps/common/Escape Simulator/EscapeSimulator.app/Contents/PlugIns/steam_api.bundle/Contents/MacOS/libsteam_api.dylib}"
[ -f "$lib" ] || { echo "No Steam library at $lib - install the game's Mac version, or set STEAM_API_LIB."; exit 1; }
out="$here/../build/tools"; mkdir -p "$out"
clang -O1 -Wall -Wextra -o "$out/steam_ticket_relay" "$here/steam_ticket_relay.c"
exec "$out/steam_ticket_relay" "$lib" "$app" "$1" "$2" ${3:+"$3"}
