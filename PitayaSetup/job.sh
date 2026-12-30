#!/bin/bash
rm -f /private/var/install/deferred_install
# Copyright 2026 Alex Garcia. SPDX-License-Identifier: Apache-2.0
# The first two lines are a whole job by themselves: PitayaSetup.cpp puts only them there to clear away what an earlier start left behind. Nothing may come between or before them.
# PitayaSetup's job. launchd runs it as /private/var/install/deferred_install, before anything graphical, and restarts when it ends with 0; with anything else the start would stop. So: away with itself first, and always 0.
# The mark /private/var/db/.io.xcr.PitayaSetup has one line. The kext writes "<n> started <try>" before it puts this job in its place; this job writes "<n> done: ..." only when all is in place, compared and on the drive, else "<n> failed <try>: ...".
# With anything but "done" the next start tries again, up to three tries in all; then macOS goes on without the package.
export PATH=/usr/bin:/bin:/usr/sbin:/sbin; sync; exec > /dev/console 2>&1 < /dev/null
M=/private/var/db/.io.xcr.PitayaSetup; read -r N _ K _ < "$M"; K="${K%%[!0-9]*}"; T=/private/var/tmp/io.xcr.PitayaSetup; F=/private/var/tmp/io.xcr.PitayaSetup.firmware; mounted= any=
mark() { [ -n "$N" ] || return 0; sync; printf '%-127.127s\n' "$N $*" > "$M.new" && sync && mv -f "$M.new" "$M"; sync; }      # a new file in place of the old one: after a power cut it is one or the other. Without a number the kext's own mark stays, so that the tries are counted
away() { [ -z "$mounted" ] || umount "$F" || umount -f "$F"; mounted=; rmdir "$F" 2>/dev/null; rm -rf /private/var/tmp/io.xcr.PitayaSetup; }
# For the boot loader, which may then close macOS's protected folders: the number of the job that is done. Behind the mark: a try that finds them closed could do nothing. Saved at once, else macOS may keep it in memory for 15 minutes.
# The settings are the machine's, and there may be more than one macOS on it: so the name has the first 8 letters of this one's volume group, as the boot loader has handed it over.
# Without it all goes on as before, with the folders open. And never waited for longer than ten seconds, as nothing starts before this job ends
told() {
    local p i s; case "$N" in ''|*[!0-9]*) return;; esac
    s="$(ioreg -a -p IODeviceTree -r -d 1 -n chosen | plutil -extract 0.apfs-preboot-uuid raw -o - - 2> /dev/null | base64 -D 2> /dev/null | head -c 8)"
    case "$s" in ''|*[!0-9A-Fa-f]*) echo "PitayaSetup: this macOS has no name in the device tree, so the settings are not told"; return;; esac; s="pitaya-setup-$s"
    { nvram "$s=$N" && nvram -s; } & p=$!; for ((i = 0; i < 100; i++)); do kill -0 "$p" 2> /dev/null || break; sleep 0.1; done; kill -9 "$p" 2> /dev/null
    [ "$i" -lt 100 ] && [ "$(nvram "$s" 2> /dev/null | cut -f2)" = "$N" ] || echo "PitayaSetup: the settings did not take $s=$N"
}
good() { trap '' TERM HUP INT; away; mark "done: $*"; told; echo "PitayaSetup: DONE at try ${K:-1}: $*. The machine restarts once, then macOS goes on"; exit 0; }
bad() {
    trap '' TERM HUP INT; away; mark "failed ${K:-1}: $*"
    if [ "${K:-1}" -lt 3 ]; then echo "PitayaSetup: try ${K:-1} of 3 FAILED: $*. The machine restarts and tries again"; else echo "PitayaSetup: try ${K:-1} of 3 FAILED: $*. No more tries: macOS goes on WITHOUT what the package brings"; fi; exit 0
}
trap 'bad "told to end"' TERM HUP INT
echo "PitayaSetup: job $N, try ${K:-1} of 3"; rm -rf /private/var/tmp/io.xcr.PitayaSetup; rm -f "$F"; mkdir -p "$F" "$T" && chmod 700 "$F" "$T" || bad "no folder to work in"
# Only the drive that macOS was started from: a stick or a card that happens to be in must neither bring a package nor stand for "there is none". Its own disk number, then the drive with this disk in it, as IOKit has them.
# As XML, because there no name of a partition can look like a key: in its names each < is written as &lt;
H="$(df -P / | awk 'NR == 2 { sub(/^.*\/dev\//, "", $1); if (match($1, /^disk[0-9]+/)) print substr($1, 1, RLENGTH) }')"
D="$(ioreg -a -r -c IOBlockStorageDriver -l | awk -v h="$H" '
    /^\t<dict>$/ { if (mine) printf "%s", all; mine = 0; all = "" }
    name && /^\t*<string>disk[0-9]+(s[0-9]+)*<\/string>$/ { n = $0; gsub(/^\t*<string>|<\/string>$/, "", n); if (n == h) mine = 1; else if (n ~ /^disk[0-9]+s[0-9]+$/) all = all n "\n" }
    { name = $0 ~ /^\t*<key>BSD Name<\/key>$/ }
    END { if (mine) printf "%s", all }')"
# Never all drives instead: better a macOS without its drivers, which everybody sees, than a package from somebody else's card
[ -n "$D" ] || bad "the drive of macOS (${H:-unknown}) was not found"
for d in $D; do
    /sbin/mount_msdos -o rdonly,nodev,nosuid,noexec "/dev/$d" "$F" 2>/dev/null || continue; any=1
    [ -f "$F/pitaya-setup/package.tgz" ] && { mounted=1; echo "PitayaSetup: the package is on $d"; break; }
    umount "$F" || umount -f "$F" || bad "$d cannot be unmounted"
done
[ -n "$mounted" ] || bad "$([ -n "$any" ] && echo "no package on the drive of macOS" || echo "no FAT partition can be read")"
cp "$F/pitaya-setup/package.tgz" "$F/pitaya-setup/SHA256" "$T/" || bad "the package cannot be read"
[ "$(shasum -a 256 "$T/package.tgz" | cut -d' ' -f1)" = "$(cut -d' ' -f1 "$T/SHA256")" ] || bad "the package is damaged"
tar -xzf "$T/package.tgz" -C "$T" || bad "the package cannot be unpacked"
[ "$(cat "$T/package/FORMAT")" = 1 ] || bad "the package has another format"
/bin/bash "$T/package/install.sh" "$T/package" / || bad "install.sh"
good "$(cat "$T/package/NAME")"
