#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause-Patent
# What this tablet has no persistent store for, kept on the Data volume across restarts:
#   - NVRAM variables. There is no NVRAM controller, so the system's writes (display brightness at startup, the startup
#     sound, the login window's language, ...) lived in memory only. The variables the loader and kernel provide at boot
#     are left alone; every other variable is saved while the system runs and at shutdown, and set again at the next boot.
#   - The last known time. With the build time it is the floor for a boot without a network whose RTC has no valid
#     offset yet (erhai-state.sh applies it early); the kernel then writes the RTC offset from it.
# And, once per Data volume, the computer's own name from its Wi-Fi address, so that tablets on one network differ.
set -u
# The saved variables include the Wi-Fi networks macOS keeps in NVRAM (preferred-networks): root only.
umask 077
dir=/private/var/db/erhai-persist
saved=$dir/nvram.txt
baseline=$dir/nvram-boot.txt
clock=/private/var/db/erhai-clock
/bin/mkdir -p "$dir" && /bin/chmod 700 "$dir"

say() { printf 'erhai-persist: %s\n' "$*"; }

# nvram -p prints NAME<tab>VALUE, binary values percent-encoded; nvram -f reads the same lines back.
current() { /usr/sbin/nvram -p 2>/dev/null | /usr/bin/awk -F '\t' 'NF >= 2'; }

# The variables set this boot before us, and those the kernel writes for itself, are not ours to keep.
keep() {
    /usr/bin/awk -F '\t' -v base="$baseline" '
        BEGIN { while ((getline line < base) > 0) { split(line, f, "\t"); skip[f[1]] = 1 } }
        !($1 in skip) && $1 != "boot-args" && $1 != "aapl,panic-info" && $1 !~ /^panicmedic/'
}

save() {
    current | keep > "$saved.new" && /bin/mv -f "$saved.new" "$saved"
}

# A new boot: record what the loader and kernel set, then put back what earlier boots kept.
session=$(/usr/sbin/sysctl -n kern.bootsessionuuid 2>/dev/null)
if [ "$session" != "$(/bin/cat "$dir/session" 2>/dev/null)" ]; then
    current > "$baseline"
    if [ -s "$saved" ]; then
        keep < "$saved" > "$dir/restore.txt"
        # One at a time: nvram -f stops at the first variable it may not set (some belong to entitled system daemons), and a
        # failed whole restore left nothing to save, so everything was lost at the next save. A variable not taken is dropped.
        restored=0 refused=
        while IFS= read -r line; do
            printf '%s\n' "$line" > "$dir/one.txt"
            if /usr/sbin/nvram -f "$dir/one.txt" 2>/dev/null; then
                restored=$((restored + 1))
            else
                refused="$refused ${line%%	*}"
            fi
        done < "$dir/restore.txt"
        /bin/rm -f "$dir/one.txt"
        [ -s "$dir/restore.txt" ] && say "restored $restored NVRAM variable(s)${refused:+; not taken:$refused}"
    fi
    printf '%s\n' "$session" > "$dir/session"
fi

# Once per Data volume: a name from the last two bytes of the Wi-Fi address (the hardware UUID without one).
if [ ! -f "$dir/named" ]; then
    mac=$(/usr/sbin/ioreg -p IODeviceTree -n chosen -r -d 1 |
        /usr/bin/sed -n 's/.*"mac-address-wifi0" = <\([0-9a-fA-F]\{12\}\)>.*/\1/p' | /usr/bin/head -n 1)
    suffix=$(printf '%s' "$mac" | /usr/bin/cut -c9-12 | /usr/bin/tr a-f A-F)
    if [ -z "$suffix" ]; then
        suffix=$(/usr/sbin/ioreg -rd1 -c IOPlatformExpertDevice |
            /usr/bin/sed -n 's/.*"IOPlatformUUID" = "\([0-9A-F]\{4\}\).*/\1/p' | /usr/bin/head -n 1)
    fi
    if [ -n "$suffix" ] && /usr/sbin/scutil --set ComputerName "OnePlus Pad 2 Pro ($suffix)" &&
        /usr/sbin/scutil --set LocalHostName "OnePlus-Pad-2-Pro-$suffix"; then
        /usr/bin/touch "$dir/named"
        say "computer name OnePlus Pad 2 Pro ($suffix), local host name OnePlus-Pad-2-Pro-$suffix"
    fi
fi

trap 'save; /usr/bin/touch "$clock"; exit 0' TERM INT HUP
/usr/bin/touch "$clock"
ticks=0
while :; do
    if ! current | keep | /usr/bin/cmp -s - "$saved" 2>/dev/null; then
        save
    fi
    ticks=$((ticks + 1))
    if [ "$ticks" -ge 10 ]; then
        /usr/bin/touch "$clock"
        ticks=0
    fi
    /bin/sleep 60 &
    wait $!
done
