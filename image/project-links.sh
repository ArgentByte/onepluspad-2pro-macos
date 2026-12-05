#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Keep the entries that directories shared with the user and other software hold for the project image.
#
# The image's programs live under /opt/erhai, which the boot bundle replaces as a whole. Shared directories
# (/usr/local/bin, /Applications, ...) stay ordinary writable directories of the Data volume and hold only
# symbolic links to the image, kept here at each boot from the image's list, so a new image needs no change
# to the Data volume by anyone else. A new Data volume's seed already holds them for its first boot. A Data volume from before the image still holds the project's files in
# those directories: they are moved to a dated directory under /private/var/db/erhai-relocated, never deleted.
#
# List lines: KIND<tab>OLD<tab>NEW, paths without the leading slash. "link" keeps /OLD a link to /NEW;
# "move" only clears a leftover /OLD.
set -u
list=${1:-/opt/erhai/share/relocated}
root=${2:-}
backup=$root/private/var/db/erhai-relocated/$(/bin/date +%Y%m%d-%H%M%S)
tab=$(printf '\t')
newline='
'
reload=
while IFS="$tab" read -r kind old new; do
    [ -n "$old" ] && [ -n "$new" ] || continue
    if [ ! -L "$root/$old" ] && [ -e "$root/$old" ]; then
        /bin/mkdir -p "$backup/$(/usr/bin/dirname "$old")" && /bin/mv "$root/$old" "$backup/$old" || continue
        printf 'project-links: moved /%s to %s\n' "$old" "$backup"
        case $old in Library/LaunchDaemons/*.plist) reload="$reload$(/usr/bin/basename "$old" .plist)$tab$new$newline" ;; esac
    fi
    if [ "$kind" = link ] && [ "$(/usr/bin/readlink "$root/$old" 2>/dev/null)" != "/$new" ]; then
        /bin/mkdir -p "$root/$(/usr/bin/dirname "$old")" && /bin/ln -sfn "/$new" "$root/$old" &&
            printf 'project-links: /%s -> /%s\n' "$old" "$new"
    fi
done < "$list"
# A link to a program that a newer image no longer has.
for entry in "$root"/usr/local/bin/* "$root"/Applications/* "$root"/Library/Scripts/*; do
    [ -L "$entry" ] || continue
    target=$(/usr/bin/readlink "$entry")
    case $target in
    /opt/erhai/*) [ -e "$root$target" ] || { /bin/rm -f "$entry"; printf 'project-links: removed %s\n' "$entry"; } ;;
    esac
done
# launchd may have loaded a moved job definition before the image's one of the same label.
printf '%s' "$reload" | while IFS="$tab" read -r label new; do
    if /bin/launchctl print "system/$label" 2>/dev/null | /usr/bin/grep -q 'path = /Library/LaunchDaemons/'; then
        /bin/launchctl bootout "system/$label"
        /bin/launchctl bootstrap system "/$new"
        printf 'project-links: reloaded %s from /%s\n' "$label" "$new"
    fi
done
