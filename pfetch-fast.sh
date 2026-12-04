#!/bin/sh
#
# pfetch-fast.sh - POSIX shell fallback of pfetch-fast for Fedora Linux.
# Everything is read from /proc, /sys and /etc in plain shell.
# The only optional process: sqlite3 / rpm to count RPM packages.

# --- system ---------------------------------------------------------------
os=Linux
while IFS='=' read -r k v; do
    if [ "$k" = PRETTY_NAME ]; then
        os=${v#\"}
        os=${os%\"}
        os=${os#\'}
        os=${os%\'}
        break
    fi
done < /etc/os-release

read -r kernel   < /proc/sys/kernel/osrelease
read -r hostname < /proc/sys/kernel/hostname
user=${USER:-${LOGNAME:-user}}

# --- host (model) ---------------------------------------------------------
host=
pn= pv= bn=
d=/sys/devices/virtual/dmi/id
[ -r $d/product_name ] && read -r pn < $d/product_name
[ -r $d/product_version ] && read -r pv < $d/product_version
case "$pn $pv" in
    *O.E.M.*|*"To Be"*|*Default*|*"System Product"*|*None*|*Undefined*|*"Not Specified"*|*INVALID*|" ")
        [ -r $d/board_name ] && read -r bn < $d/board_name
        case "$bn" in
            *O.E.M.*|*"To Be"*|*Default*|*None*|*Undefined*|*"Not Specified"*|*INVALID*|"") ;;
            *) host=$bn ;;
        esac
    ;;
    *)
        host="${pn}${pn:+${pv:+ }}${pv}"
    ;;
esac

# --- uptime ---------------------------------------------------------------
IFS=. read -r s _ < /proc/uptime
d=$((s / 86400)) h=$((s / 3600 % 24)) m=$((s / 60 % 60))
up=
[ "$d" -gt 0 ] && up="${d}d "
[ "$h" -gt 0 ] && up="${up}${h}h "
[ "$m" -gt 0 ] && up="${up}${m}m"
[ "$up" ] || up=0m

# --- packages (rpm + flatpak) ---------------------------------------------
rpm_count=
for rpmdb in /var/lib/rpm/rpmdb.sqlite /usr/lib/sysimage/rpm/rpmdb.sqlite; do
    if [ -r "$rpmdb" ] && command -v sqlite3 >/dev/null 2>&1; then
        # Name_key_idx covering-index scan is ~95x faster than scanning Packages.
        rpm_count=$(sqlite3 -readonly "$rpmdb" 'select count(*) from Name' 2>/dev/null)
        [ -n "$rpm_count" ] && break
        rpm_count=$(sqlite3 -readonly "$rpmdb" 'select count(*) from Packages' 2>/dev/null)
        [ -n "$rpm_count" ] && break
    fi
done
if [ -z "$rpm_count" ] && command -v rpm >/dev/null 2>&1; then
    rpm_count=$(rpm -qa 2>/dev/null | wc -l)
    rpm_count=${rpm_count#"${rpm_count%%[![:space:]]*}"}
fi

fp_count=0
for fp_dir in /var/lib/flatpak/app "${HOME}/.local/share/flatpak/app"; do
    if [ -d "$fp_dir" ]; then
        for app in "$fp_dir"/*; do
            [ -d "$app" ] && fp_count=$((fp_count + 1))
        done
    fi
done

pkgs=
if [ -n "$rpm_count" ] && [ "$fp_count" -gt 0 ]; then
    pkgs="$rpm_count (rpm), $fp_count (flatpak)"
elif [ -n "$rpm_count" ]; then
    pkgs="$rpm_count"
elif [ "$fp_count" -gt 0 ]; then
    pkgs="$fp_count (flatpak)"
fi

# --- memory ---------------------------------------------------------------
mem_full=0 mem_avail=0
while IFS=':k ' read -r key val _; do
    case $key in
        MemTotal)     mem_full=$val ;;
        MemAvailable) mem_avail=$val; break ;;
    esac
done < /proc/meminfo
mem=
[ "$mem_full" -gt 0 ] && mem="$(((mem_full - mem_avail) / 1024))M / $((mem_full / 1024))M"

# --- output: dynamic rows + ascii in a single pass ------------------------
row=0
add_row() {
    [ -n "$2" ] || return 0
    row=$((row + 1))
    eval "lbl_${row}=\$1; val_${row}=\$2"
}

add_row "@"      "${user}@${hostname}"
add_row "os"     "$os"
add_row "host"   "$host"
add_row "kernel" "$kernel"
add_row "uptime" "$up"
add_row "pkgs"   "$pkgs"
add_row "memory" "$mem"

n=0
while IFS= read -r a; do
    n=$((n + 1))
    printf '\033[1;34m%-20s\033[0m' "$a"
    if [ "$n" -le "$row" ]; then
        eval "l=\$lbl_${n}; v=\$val_${n}"
        if [ "$l" = "@" ]; then
            printf '\033[1;35m%s\033[1;34m@\033[1;35m%s\033[0m' "$user" "$hostname"
        else
            printf '\033[1;34m%-7s\033[0m%s' "$l" "$v"
        fi
    fi
    printf '\n'
done <<'EOF'
        ,'''''.
       |   ,.  |
       |  |  '_'
  ,....|  |..
.'  ,_;|   ..'
|  |   |  |
|  ',_,'  |
 '.     ,'
   '''''
EOF
