#!/usr/bin/env bash
# Publish a local Data Pump satellite element update. Run only when desired.
set -euo pipefail

usage() {
    cat <<'HELP'
Usage: ./update-satellite-predictions.sh [FILE|-]

Download current AMSAT GP elements, or import a local TLE or AMSAT KVN file.
Use - to read TLE or KVN data from standard input. One satellite is sufficient.
Each update is saved as paired timestamped -TLE.tle and -OMM.kvn files in the
Data Pump satellites-predictions directory. The application uses full GP
precision when available. XDG_DATA_HOME is honored on Linux. No Data Pump
process is started. Use Reload predictions in Matrix's Gpredict panel, Apply
in Legacy Satellite, or reopen Screensaver to use the new files.
HELP
}
fail() { printf 'Satellite update: %s\n' "$*" >&2; exit 1; }

case ${1-} in
    -h|--help) usage; exit 0 ;;
esac
[ "$#" -le 1 ] || fail "Expected at most one input file. See --help."
input=${1-}
script_dir=$(cd -- "$(dirname -- "$0")" && pwd -P)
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
helper=
published_tle=
published_kvn=
cleanup() {
    if [ -n "$published_tle" ] && [ -z "$published_kvn" ] && [ "$published_tle" -ef "$stage/orbits.tle" ]; then
        rm -f "$published_tle"
    fi
    rm -f "$stage/orbits.tle" "$stage/orbits.kvn" "$stage/orbit-update"
    rmdir "$stage" 2>/dev/null || :
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if [ -n "${DATAPUMP_ORBIT_UPDATE:-}" ]; then
    helper=$DATAPUMP_ORBIT_UPDATE
    [ "${helper#/}" != "$helper" ] && [ -x "$helper" ] ||
        fail "DATAPUMP_ORBIT_UPDATE must name an executable absolute helper path."
elif [ -x "$script_dir/datapump-orbit-update" ]; then
    helper=$script_dir/datapump-orbit-update
elif [ -x "$script_dir/build/dev/datapump-orbit-update" ]; then
    helper=$script_dir/build/dev/datapump-orbit-update
else
    # A source checkout can run this script before the project has been built.
    # Compile the same trusted in-tree numeric implementation into the private
    # staging directory. Never compile downloaded or user-supplied source.
    compiler=${CXX:-c++}
    command -v "$compiler" >/dev/null 2>&1 || fail "Build the app or install a C++20 compiler to use this updater."
    [ -f "$script_dir/tools/orbit_update.cpp" ] &&
    [ -f "$script_dir/src/satellite/orbital_files.cpp" ] &&
    [ -f "$script_dir/src/satellite/orbit.cpp" ] &&
    [ -f "$script_dir/src/satellite/gp.cpp" ] &&
    [ -f "$script_dir/third_party/sgp4/SGP4.cpp" ] ||
        fail "No orbital helper is installed and trusted source files are unavailable."
    "$compiler" -std=c++20 -O2 -I"$script_dir/include" -I"$script_dir/third_party/sgp4" \
        "$script_dir/tools/orbit_update.cpp" "$script_dir/src/satellite/orbital_files.cpp" \
        "$script_dir/src/satellite/orbit.cpp" "$script_dir/src/satellite/gp.cpp" \
        "$script_dir/third_party/sgp4/SGP4.cpp" -o "$stage/orbit-update" ||
        fail "Could not build the local orbital helper."
    helper=$stage/orbit-update
fi

# Parse the complete input before it can publish either output. Network data
# is piped directly to the local validator and never staged in raw form.
if [ -z "$input" ]; then
    command -v curl >/dev/null 2>&1 || fail "curl is required for downloading."
    curl --disable --fail --location --silent --show-error --proto '=https' --proto-redir '=https' \
        --connect-timeout 15 --max-time 90 --max-filesize 4194304 \
        'https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn' |
        "$helper" "$stage/orbits.tle" "$stage/orbits.kvn" ||
        fail "Downloaded orbital data was invalid or could not be checked."
elif [ "$input" = - ]; then
    "$helper" "$stage/orbits.tle" "$stage/orbits.kvn" ||
        fail "Input orbital data was invalid or could not be checked."
else
    [ -f "$input" ] || fail "Input must be a regular file."
    cat -- "$input" | "$helper" "$stage/orbits.tle" "$stage/orbits.kvn" ||
        fail "Input orbital data was invalid or could not be checked."
fi
[ -s "$stage/orbits.tle" ] && [ -s "$stage/orbits.kvn" ] ||
    fail "The orbital helper did not produce both validated formats."

base=$(date -u '+%Y-%m-%d-%H_%M')
highest=-1
# All three supported event shapes occupy a numeric suffix together, so a
# legacy .satpred and a paired high precision event cannot share a timestamp.
for path in "$dir/$base.satpred" "$dir/$base-TLE.tle" "$dir/$base-OMM.kvn" \
            "$dir/$base"-[0-9][0-9][0-9].satpred \
            "$dir/$base"-[0-9][0-9][0-9]-TLE.tle \
            "$dir/$base"-[0-9][0-9][0-9]-OMM.kvn; do
    [ -e "$path" ] || [ -L "$path" ] || continue
    name=${path##*/}
    case $name in
        "$base.satpred"|"$base-TLE.tle"|"$base-OMM.kvn") n=0 ;;
        *) remainder=${name#"$base"-}; n=${remainder%%[-.]*}
           case $n in [0-9][0-9][0-9]) n=$((10#$n)) ;; *) continue ;; esac ;;
    esac
    [ "$n" -le "$highest" ] || highest=$n
done

# Hard links publish immutable files without replacing a concurrent writer.
# Roll back the first companion if its partner cannot be published.
while :; do
    n=$((highest+1))
    [ "$n" -le 999 ] || fail "Too many updates in this minute."
    if [ "$n" -eq 0 ]; then stem=$base; else stem=$base-$(printf '%03d' "$n"); fi
    tle_dest=$dir/$stem-TLE.tle
    kvn_dest=$dir/$stem-OMM.kvn
    if [ -e "$tle_dest" ] || [ -L "$tle_dest" ] ||
       [ -e "$kvn_dest" ] || [ -L "$kvn_dest" ]; then highest=$n; continue; fi
    if ! ln "$stage/orbits.tle" "$tle_dest" 2>/dev/null; then
        if [ -e "$tle_dest" ] || [ -L "$tle_dest" ]; then highest=$n; continue; fi
        fail "Cannot publish the TLE file in $dir."
    fi
    published_tle=$tle_dest
    if ln "$stage/orbits.kvn" "$kvn_dest" 2>/dev/null; then
        published_kvn=$kvn_dest
        printf 'Saved %s and %s\n' "$tle_dest" "$kvn_dest"
        break
    fi
    if [ "$tle_dest" -ef "$stage/orbits.tle" ]; then rm -f "$tle_dest"; fi
    published_tle=
    if [ -e "$kvn_dest" ] || [ -L "$kvn_dest" ]; then highest=$n; continue; fi
    fail "Cannot publish the higher precision file in $dir."
done
