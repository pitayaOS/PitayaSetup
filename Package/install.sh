#!/bin/bash
# Copyright 2026 Alex Garcia
# SPDX-License-Identifier: Apache-2.0
# install.sh <the package, unpacked> <root>: installs what the package's list PLACES names (Format.md), below <root>, as root's. Ends with 0 only if all is right.
# May be cut off anywhere and begun again: each part stands beside its place first, as <name>.new, is compared with the package's list there and only then takes its place. The parts are done in the order of the list, so what names a program comes behind it.
# So early in a start only little of macOS works: no question about certificates, and no python3, which would open a window
set -euo pipefail; umask 022; P="$1"; R="${2%/}"; made=() whole=
own() { [ "$(id -u)" != 0 ] || chown -R root:wheel "$1"; }
stop() { echo "PitayaSetup: $*"; exit 1; }
# Apple's bash 3.2 ends with 0 when it stumbles over a variable without a value, so only the last line says that all is done
trap '[ -n "$whole" ] || { for x in ${made[@]+"${made[@]}"}; do rm -rf "$x"; done; exit 1; }' EXIT
[ "$(cat "$P/FORMAT")" = 1 ] || stop "the package has another format"
(cd "$P/files" && shasum -a 256 -c --quiet ../SUMS) || stop "the package's files are not as listed"
[ "$(find "$P/files" ! -type d ! -type l | wc -l)" -eq "$(wc -l < "$P/SUMS")" ] || stop "the package has files that are not listed"
good() { case "$1" in /*) ;; *) stop "'$1' is no whole path";; esac; case "$1/" in *//*|*/../*|*/./*) stop "'$1' is no good path";; esac; }
# <path> [signed]: a bundle, as a whole. The old one stands aside as <name>.old until the new one is in its place; if a power cut came between, the next run puts it back first
folder() {
    local p="${1#/}" to="$R$1" n="$R$1.new" o="$R$1.old"; [ -e "$to" ] || [ ! -e "$o" ] || mv "$o" "$to"; echo "PitayaSetup: copying $(basename "$1")"; made+=("$n"); rm -rf "$n"; cp -R "$P/files/$p" "$n"; own "$n"; chmod -R u=rwX,go=rX "$n"
    awk -v p="$p/" '{ f = substr($0, 67); sub(/^\.\//, "", f); if (index(f, p) == 1) print $1 "  ./" substr(f, length(p) + 1) }' "$P/SUMS" > "$P/SUMS.part"; [ -s "$P/SUMS.part" ] || stop "$1 is not in the package's list"
    (cd "$n" && shasum -a 256 -c --quiet "$P/SUMS.part") || stop "the copy of $1 is not as listed"
    [ "${2:-}" != signed ] || codesign -v "$n" || stop "the signature of $1 does not fit"
    sync; rm -rf "$o"; [ ! -e "$to" ] || mv "$to" "$o"; mv "$n" "$to" || { [ ! -e "$o" ] || mv "$o" "$to"; stop "$1 could not take its place"; }; sync; rm -rf "$o"
}
# <path> <mode>: one file. Folders above it that are missing are made
file() {
    local to="$R$1" up; echo "PitayaSetup: copying $(basename "$1")"; up="$(dirname "$to")"; [ -d "$up" ] || { mkdir -p "$up"; own "$up"; chmod 755 "$up"; }
    made+=("$to.new"); rm -rf "$to.new"; cp "$P/files/${1#/}" "$to.new"; own "$to.new"; chmod "$2" "$to.new"; cmp "$P/files/${1#/}" "$to.new"; sync; mv -f "$to.new" "$to"
}
# <property list> <key> <type> <value>: one setting, in a copy that then takes the list's place. A list that cannot be read (half of one, after a power cut) is made anew; all other settings stay
setting() {
    local s="$R$1"; made+=("$s.new"); rm -f "$s.new"
    if [ -s "$s" ] && plutil -lint -s "$s" 2>/dev/null; then cp "$s" "$s.new"; else plutil -create binary1 "$s.new"; fi
    plutil -replace "$2" "-$3" "$4" "$s.new"; [ "$(plutil -extract "$2" raw -o - "$s.new")" = "$4" ] || stop "$2 was not set"; own "$s.new"; chmod 644 "$s.new"; sync; mv -f "$s.new" "$s"
}
n=0
while IFS=$'\t' read -r kind path a b c || [ -n "${kind:-}" ]; do
    good "$path"; n=$((n + 1))
    case "$kind" in
    needs) [ -d "$R$path" ] || stop "no $R$path: it is Apple's, and one that we make would lack its protection";;
    folder) case "$path" in */?*.app|*/?*.bundle|*/?*.framework|*/?*.kext|*/?*.plugin) ;; *) stop "'$path' is no bundle: all that is in it would be replaced";; esac
        case "${a:-}" in ''|signed) ;; *) stop "'$a' is not 'signed'";; esac; folder "$path" "${a:-}";;
    file) case "$a" in [0-7][0-7][0-7]) ;; *) stop "'$a' are no rights";; esac; file "$path" "$a";;
    setting) case "$b" in bool|integer|string) ;; *) stop "'$b' is no kind of setting";; esac; setting "$path" "$a" "$b" "$c";;
    *) stop "the list has '$kind', which this version does not know";;
    esac
done < "$P/PLACES"
[ $n -gt 0 ] || stop "the list is empty"
sync; (cd "$R/" && shasum -a 256 -c --quiet "$P/SUMS") || stop "the copies are not as listed"
echo "PitayaSetup: $(wc -l < "$P/SUMS" | tr -d ' ') files in place, all compared"; whole=1
