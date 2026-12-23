#!/usr/bin/env bash
# Publish a local Data Pump satellite element update. Run only when desired.
set -euo pipefail

usage() {
    cat <<'HELP'
Usage: ./update-satellite-predictions.sh [FILE|-]

Download the current AMSAT TLEs with curl, or import a local TLE file.
Use - to read TLEs from standard input. One satellite is sufficient.
The update is written as a new timestamped .satpred file in the Data Pump
satellites-predictions directory. XDG_DATA_HOME is honored on Linux.
No Data Pump process is started. Use Reload predictions in Matrix's Gpredict
panel, Apply in Legacy Satellite, or reopen Screensaver to use the new file.
HELP
}
fail() { printf 'Satellite update: %s\n' "$*" >&2; exit 1; }

case ${1-} in
    -h|--help) usage; exit 0 ;;
esac
[ "$#" -le 1 ] || fail "Expected at most one input file. See --help."
input=${1-}
case $(uname -s) in
    Darwin) root=${HOME:?HOME must be set}/Library/Application\ Support/datapump ;;
    *)
        data_home=${XDG_DATA_HOME:-}
        case $data_home in
            //*) fail "The data directory must be a local path." ;;
            /*) ;;
            *) data_home=${HOME:?HOME must be set}/.local/share ;;
        esac
        root=$data_home/datapump ;;
esac
case $root in //*|*://*) fail "The data directory must be a local path." ;;
    /*) ;; *) fail "The data directory must be an absolute path." ;; esac
dir=$root/satellites-predictions
umask 077
mkdir -p "$dir"
stage=$(mktemp -d "$dir/.datapump-update.XXXXXXXX") || fail "Cannot create staging directory."
cleanup() { rm -f "$stage/input" "$stage/event"; rmdir "$stage" 2>/dev/null || :; }
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

# Limit local and stdin input even if its size changes while reading.
if [ -z "$input" ]; then
    command -v curl >/dev/null 2>&1 || fail "curl is required for downloading."
    curl --disable --fail --location --silent --show-error --proto '=https' --proto-redir '=https' \
        --connect-timeout 15 --max-time 90 \
        --max-filesize 4194304 --output "$stage/input" \
        'https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.tle'
elif [ "$input" = - ]; then
    head -c 4194305 > "$stage/input"
else
    [ -f "$input" ] || fail "Input must be a regular file."
    head -c 4194305 < "$input" > "$stage/input"
fi
size=$(wc -c < "$stage/input")
if [ "$size" -le 0 ] || [ "$size" -gt 4194304 ]; then fail "Input is empty or exceeds 4 MiB."; fi
[ "$(LC_ALL=C tr -d '\000' < "$stage/input" | wc -c)" -eq "$size" ] || fail "NUL byte in TLE file."

# Check each fixed-column TLE before writing any publishable records.
# Names are ignored. Only the validated element lines enter the output.
if ! LC_ALL=C awk '
function bad(message) {
    print "Satellite update: " message > "/dev/stderr"
    failed=1
    exit 1
}
function checksum(line,   i,c,sum) {
    sum=0
    for (i=1;i<=68;i++) {
        c=substr(line,i,1)
        if (c ~ /[0-9]/) sum+=c+0
        else if (c=="-") sum++
        else if (c !~ /[ A-Z+.]/) return 0
    }
    return substr(line,69,1) ~ /[0-9]/ && sum%10==substr(line,69,1)+0
}
function catalog(line,   raw,c,n) {
    raw=substr(line,3,5)
    if (raw ~ /^[0-9][0-9][0-9][0-9][0-9]$/) return raw+0
    c=substr(raw,1,1)
    n=index("ABCDEFGHJKLMNPQRSTUVWXYZ",c)
    if (!n || substr(raw,2) !~ /^[0-9][0-9][0-9][0-9]$/) return -1
    return (n+9)*10000+substr(raw,2)+0
}
BEGIN { print "DATAPUMP-SATELLITES 1" }
{
    sub(/\r$/, "")
    if ($0 ~ /^1 /) {
        if (pending) bad("TLE line 1 has no line 2.")
        if (length($0)!=69 || !checksum($0)) bad("Invalid TLE line 1 or checksum.")
        id=catalog($0)
        if (id<=0 || seen[id]) bad("Invalid or duplicate satellite ID.")
        first=$0
        pending=1
        named=0
    } else if ($0 ~ /^2 /) {
        if (!pending) bad("TLE line 2 has no line 1.")
        if (length($0)!=69 || !checksum($0) || catalog($0)!=id)
            bad("Invalid or mismatched TLE line 2.")
        printf "TLE %d\n%s\n%s\n",id,first,$0
        seen[id]=1
        if (++count>8192) bad("More than 8192 satellites.")
        pending=0
    } else {
        if (pending) bad("TLE line 1 has no line 2.")
        if ($0 ~ /^[[:space:]]*$/) next
        if ($0 ~ /^[[:space:]]*[<\[{}]/ || $0 ~ /[[:cntrl:]]/)
            bad("Unexpected content in TLE file.")
        if (named) bad("Unexpected extra satellite name or invalid TLE.")
        named=1
    }
}
END {
    if (failed) exit 1
    if (pending || named || !count) bad("Incomplete TLE records.")
    print "END"
}' "$stage/input" > "$stage/event"; then
    fail "No update was published."
fi
size=$(wc -c < "$stage/event")
[ "$size" -le 4194304 ] || fail "The resulting update exceeds 4 MiB."

base=$(date -u '+%Y-%m-%d-%H_%M')
# Choose a suffix after all existing events in this minute, including gaps.
# ln fails if another writer wins the race, so retry without overwriting.
while :; do
    highest=-1
    for path in "$dir/$base.satpred" "$dir/$base"-[0-9][0-9][0-9].satpred; do
        [ -e "$path" ] || [ -L "$path" ] || continue
        case ${path##*/} in
            "$base.satpred") n=0 ;;
            *) n=${path##*"$base"-}; n=${n%.satpred}
               case $n in
                   00[1-9]) n=${n#00} ;;
                   0[1-9][0-9]) n=${n#0} ;;
                   [1-9][0-9][0-9]) ;;
                   *) continue ;;
               esac ;;
        esac
        [ "$n" -le "$highest" ] || highest=$n
    done
    n=$((highest+1))
    [ "$n" -le 999 ] || fail "Too many updates in this minute."
    if [ "$n" -eq 0 ]; then
        dest=$dir/$base.satpred
    else
        dest=$dir/$base-$(printf '%03d' "$n").satpred
    fi
    if [ -e "$dest" ] || [ -L "$dest" ]; then continue; fi
    if ln "$stage/event" "$dest" 2>/dev/null; then
        printf 'Saved %s\n' "$dest"
        break
    fi
    # Retry only on collision; other filesystem failures need attention.
    [ -e "$dest" ] || [ -L "$dest" ] || fail "Cannot publish update in $dir."
done
