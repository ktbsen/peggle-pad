#!/usr/bin/env bash
# peggle-pad installer for Linux: SteamOS, Steam Deck, Steam Machine, Bazzite or any Linux desktop.
#
# What it does, in plain words:
#   1. Finds your Steam libraries (native Steam and Flatpak, every library folder, SD card included).
#   2. For Peggle Deluxe and Peggle Nights, if installed: copies wsock32.dll into the game folder.
#      It skips a game that is running. Another mod's wsock32.dll is renamed to
#      wsock32.dll.peggle-pad-backup.
#   3. Tells Proton to use that file instead of its own built-in wsock32: adds one line,
#      "wsock32"="native,builtin", to the game's own Wine settings file
#      (steamapps/compatdata/<app id>/pfx/user.reg). It keeps a copy of that file first, as
#      user.reg.peggle-pad-backup. This is the same as the launch option WINEDLLOVERRIDES="wsock32=n,b".
# It never changes the game's own files, never downloads anything and needs no sudo.
#
#   ./install.sh               install
#   ./install.sh --uninstall   remove again: deletes wsock32.dll, peggle-pad.ini and peggle-pad.log,
#                              puts back a renamed wsock32.dll and takes the line out of user.reg
#
# Run it with the game closed. Start each game once from Steam before installing, so its user.reg exists.
set -u

UNINSTALL=0
case "${1:-}" in
    --uninstall|-u|uninstall) UNINSTALL=1 ;;
    "") ;;
    *) echo "Usage: $0 [--uninstall]"; exit 2 ;;
esac

HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/wsock32.dll"
[ -f "$SRC" ] || SRC="$HERE/dist/wsock32.dll"

say()  { printf '%s\n' "$*"; }
ok()   { printf '\033[32m%s\033[0m\n' "$*"; }
warn() { printf '\033[33m%s\033[0m\n' "$*"; }
err()  { printf '\033[31m%s\033[0m\n' "$*"; }

is_ours() { grep -a -q "peggle-pad" "$1" 2>/dev/null && grep -a -q "PegglePadVersion" "$1" 2>/dev/null; }

say ""
say "peggle-pad: controller support for Peggle Deluxe and Peggle Nights"
say ""

if [ "$UNINSTALL" = 0 ] && ! is_ours "$SRC"; then
    err "Could not find peggle-pad's wsock32.dll next to this script (or in dist/)."
    exit 1
fi

# Steam roots: native, the usual symlink, and the Flatpak version.
ROOTS=()
for r in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.steam/root" \
         "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    [ -d "$r/steamapps" ] && ROOTS+=("$(readlink -f "$r")")
done
if [ "${#ROOTS[@]}" = 0 ]; then err "Could not find Steam in your home folder."; exit 1; fi

# Libraries: each root, plus every "path" in libraryfolders.vdf.
LIBS=()
for r in "${ROOTS[@]}"; do
    LIBS+=("$r")
    vdf="$r/steamapps/libraryfolders.vdf"
    [ -f "$vdf" ] || continue
    while IFS= read -r p; do [ -d "$p/steamapps" ] && LIBS+=("$(readlink -f "$p")"); done \
        < <(sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)"[[:space:]]*$/\1/p' "$vdf")
done
mapfile -t LIBS < <(printf '%s\n' "${LIBS[@]}" | sort -u)

# The override line in the prefix. Only touched while the game (and its wineserver) is not running,
# because Wine writes user.reg back when it exits.
set_override() {   # $1 = user.reg, $2 = add|remove
    local reg="$1" tmp
    tmp="$(mktemp)" || return 1
    if [ "$2" = add ]; then
        if grep -q '^"wsock32"=' <(awk '/^\[Software\\\\Wine\\\\DllOverrides\]/{p=1;next} /^\[/{p=0} p' "$reg"); then
            rm -f "$tmp"; return 0
        fi
        if grep -q '^\[Software\\\\Wine\\\\DllOverrides\]' "$reg"; then
            awk '{print} /^\[Software\\\\Wine\\\\DllOverrides\]/{s=1;next} s==1 && /^#time=/{print "\"wsock32\"=\"native,builtin\""; s=2}
                 END{}' "$reg" > "$tmp"
            # section without a #time line: put it right after the header
            grep -q '^"wsock32"="native,builtin"' "$tmp" ||
                awk '{print} /^\[Software\\\\Wine\\\\DllOverrides\]/{print "\"wsock32\"=\"native,builtin\""}' "$reg" > "$tmp"
        else
            { cat "$reg"; printf '\n[Software\\\\Wine\\\\DllOverrides]\n"wsock32"="native,builtin"\n'; } > "$tmp"
        fi
    else
        awk '/^\[Software\\\\Wine\\\\DllOverrides\]/{p=1;print;next} /^\[/{p=0} !(p && /^"wsock32"=/)' "$reg" > "$tmp"
    fi
    cat "$tmp" > "$reg" && rm -f "$tmp"
}

found=0; failed=0
for game in "3480|Peggle Deluxe|Peggle.exe" "3540|Peggle Nights|PeggleNights.exe"; do
    IFS='|' read -r id name exe <<< "$game"
    dir=""; lib=""
    for l in "${LIBS[@]}"; do
        acf="$l/steamapps/appmanifest_$id.acf"
        d="$l/steamapps/common/$name"
        if [ -f "$acf" ]; then
            inst="$(sed -n 's/^[[:space:]]*"installdir"[[:space:]]*"\(.*\)"[[:space:]]*$/\1/p' "$acf" | head -1)"
            [ -n "$inst" ] && d="$l/steamapps/common/$inst"
        fi
        if [ -f "$d/$exe" ]; then dir="$d"; lib="$l"; break; fi
    done
    if [ -z "$dir" ]; then say "$name: not installed, skipping."; continue; fi
    found=$((found + 1))
    say "$name: $dir"

    if pgrep -f -i "popcapgame1\.exe|\\\\$exe" >/dev/null 2>&1; then
        warn "    The game is running. Quit it and run this again."
        failed=$((failed + 1)); continue
    fi

    reg="$lib/steamapps/compatdata/$id/pfx/user.reg"
    dll="$dir/wsock32.dll"

    if [ "$UNINSTALL" = 1 ]; then
        if [ -f "$dll" ]; then
            if is_ours "$dll"; then rm -f "$dll"; ok "    wsock32.dll removed"
            else warn "    wsock32.dll is not from peggle-pad, leaving it alone"; fi
        fi
        [ -f "$dll.peggle-pad-backup" ] && [ ! -f "$dll" ] && mv "$dll.peggle-pad-backup" "$dll" && ok "    the previous wsock32.dll is back"
        rm -f "$dir/peggle-pad.ini" "$dir/peggle-pad.log"
        if [ -f "$reg" ]; then set_override "$reg" remove && ok "    Proton override removed"; fi
        continue
    fi

    if [ -f "$dll" ] && ! is_ours "$dll"; then
        warn "    There is already a wsock32.dll here that is not from peggle-pad."
        warn "    It is kept as wsock32.dll.peggle-pad-backup."
        mv -f "$dll" "$dll.peggle-pad-backup"
    fi
    if ! cp -f "$SRC" "$dll"; then err "    Could not copy wsock32.dll"; failed=$((failed + 1)); continue; fi
    ok "    wsock32.dll installed"

    if [ -f "$reg" ]; then
        cp -n "$reg" "$reg.peggle-pad-backup" 2>/dev/null
        if set_override "$reg" add; then ok "    Proton told to use it (wsock32=native,builtin in the game's prefix)"
        else err "    Could not change $reg"; failed=$((failed + 1)); fi
    else
        warn "    The game has no Proton prefix yet. Either start it once from Steam, quit, and run this"
        warn "    again, or set its launch options in Steam (Properties > General > Launch options) to:"
        warn "        WINEDLLOVERRIDES=\"wsock32=n,b\" %command%"
    fi
done

say ""
if [ "$found" = 0 ]; then err "Found neither Peggle Deluxe nor Peggle Nights in your Steam libraries."; exit 1; fi
if [ "$failed" != 0 ]; then warn "Not everything worked. See above."; exit 1; fi
if [ "$UNINSTALL" = 1 ]; then ok "Done. The games are as before."
else
    ok "Done. Start the game from Steam as usual (also in Game Mode), with the controller connected."
    say "It works when peggle-pad.log appears in the game folder and says 'pad: controller connected'."
    say "To remove: ./install.sh --uninstall"
fi
