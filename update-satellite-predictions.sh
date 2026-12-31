#!/usr/bin/env bash
# Publish a local Data Pump satellite element update. Run only when desired.
set -euo pipefail

# Required NORAD catalog, including listening and Tunnel-only spacecraft.
# This list travels with the script, independently of the source tree.
satellites=(
    7530    # AO-7
    24278   # FO-29
    25544   # ISS
    27607   # SO-50
    39444   # AO-73
    43700   # QO-100
    43803   # JO-97
    44881   # TO-108
    44909   # RS-44
    59112   # SONATE-2
    62391   # LASARsat
    101101  # SO-131 / UNNE-1B
)

usage() {
    cat <<'HELP'
Usage: ./update-satellite-predictions.sh [--no-rebuild | FILE | -]

With no arguments, download the full Data Pump catalog from AMSAT and
request any missing or older orbits individually from CelesTrak. In a
source checkout, update the built-in records and run ./build.sh as well.
Use --no-rebuild to download and save files only. For a standalone copy,
put this script beside a matching datapump-gui or pump executable. It
validates the script's catalog offline without opening a window.

FILE or - imports a local TLE or GP KVN file or standard input, even for
one satellite. These offline imports never change the built-in records.
Each update saves a timestamped -TLE.tle and -OMM.kvn pair in the shared
satellites-predictions directory. XDG_DATA_HOME is honored on Linux.
Reload predictions in the application to read the files. The script
does not install, start or restart Data Pump.
HELP
}
fail() { printf 'Satellite update: %s\n' "$*" >&2; exit 1; }

rebuild=auto
case ${1-} in
    -h|--help) usage; exit 0 ;;
    --no-rebuild) rebuild=no; shift; [ "$#" -eq 0 ] || fail "Use --no-rebuild alone." ;;
esac
[ "$#" -le 1 ] || fail "Expected at most one input file. See --help."
input=${1-}
script_dir=$(cd -- "$(dirname -- "$0")" && pwd -P)
catalog=$script_dir/src/satellite/elements.inc
if [ -n "$input" ]; then
    rebuild=no
elif [ "$rebuild" = auto ]; then
    if [ -f "$script_dir/CMakeLists.txt" ] && [ -x "$script_dir/build.sh" ] &&
       [ -f "$script_dir/tools/orbit_update.cpp" ] && [ -f "$script_dir/src/satellite/elements.cpp" ] &&
       [ -f "$catalog" ] && [ ! -L "$catalog" ] && [ -w "${catalog%/*}" ] &&
       command -v cmake >/dev/null 2>&1; then
        rebuild=yes
    else
        printf '%s\n' 'No writable source checkout with build tools here. Saving prediction files only.'
        rebuild=no
    fi
fi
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
original_umask=$(umask)
umask 077
mkdir -p "$dir"
stage=$(mktemp -d "$dir/.datapump-update.XXXXXXXX") || fail "Cannot create staging directory."
helper=
app=
candidate=
published_tle=
published_kvn=
cleanup() {
    if [ -n "$published_tle" ] && [ -z "$published_kvn" ] && [ "$published_tle" -ef "$stage/orbits.tle" ]; then
        rm -f "$published_tle"
    fi
    if [ -n "$candidate" ]; then rm -f "$candidate"; fi
    rm -f "$stage/orbits.tle" "$stage/orbits.kvn" "$stage/orbit-update" \
        "$stage/selected.kvn" "$stage/missing" "$stage/current.inc" "$stage/elements.inc"
    rmdir "$stage" 2>/dev/null || :
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if [ -n "${DATAPUMP_ORBIT_UPDATE:-}" ]; then
    helper=$DATAPUMP_ORBIT_UPDATE
    if [ "${helper#/}" = "$helper" ] || [ ! -x "$helper" ]; then
        fail "DATAPUMP_ORBIT_UPDATE must name an executable absolute helper path."
    fi
else
    for binary in datapump-gui pump datapump-tui datapump-fb; do
        if [ -x "$script_dir/$binary" ] &&
           [ "$("$script_dir/$binary" --orbit-update --check </dev/null 2>/dev/null)" = datapump-orbits-v1 ]; then
            app=$script_dir/$binary
            break
        fi
    done
    if [ -z "$app" ] && [ -x "$script_dir/datapump-orbit-update" ]; then
        helper=$script_dir/datapump-orbit-update
    fi
fi
if [ -z "$app$helper" ] && [ -x "$script_dir/build/dev/datapump-orbit-update" ]; then
    helper=$script_dir/build/dev/datapump-orbit-update
    # A checkout may have a helper built before this update or a newer
    # catalog. In that case bootstrap from this checkout's trusted sources.
    for src in tools/orbit_update.cpp src/satellite/{elements.cpp,elements.inc,orbit_update.cpp,orbital_files.cpp,orbit.cpp,gp.cpp} \
               include/datapump/satellite/{catalog,orbital_files,orbit_update,orbit,gp}.hpp; do
        if [ "$script_dir/$src" -nt "$helper" ]; then helper=; break; fi
    done
fi
if [ -z "$app$helper" ]; then
    # A source checkout can run this script before the project has been built.
    # Compile the same trusted in-tree numeric implementation into the private
    # staging directory. Never compile downloaded or user-supplied source.
    [ -f "$script_dir/src/satellite/orbit_update.cpp" ] ||
        fail "Place this script beside a matching Data Pump binary with --orbit-update support."
    compiler=${CXX:-c++}
    command -v "$compiler" >/dev/null 2>&1 || fail "Build the app or install a C++20 compiler to use this updater."
    for src in tools/orbit_update.cpp src/satellite/{elements.cpp,elements.inc,orbital_files.cpp,orbit.cpp,gp.cpp} \
               third_party/sgp4/SGP4.cpp; do
        [ -f "$script_dir/$src" ] || fail "Missing orbital helper source: $src"
    done
    "$compiler" -std=c++20 -O2 -I"$script_dir/include" -I"$script_dir/third_party/sgp4" \
        "$script_dir/tools/orbit_update.cpp" "$script_dir/src/satellite/elements.cpp" \
        "$script_dir/src/satellite/orbit_update.cpp" "$script_dir/src/satellite/orbital_files.cpp" \
        "$script_dir/src/satellite/orbit.cpp" "$script_dir/src/satellite/gp.cpp" \
        "$script_dir/third_party/sgp4/SGP4.cpp" -o "$stage/orbit-update" ||
        fail "Could not build the local orbital helper."
    helper=$stage/orbit-update
fi

convert_orbits() {
    if [ -n "$app" ]; then "$app" --orbit-update "$@"; else "$helper" "$@"; fi
}

download() {
    curl --disable --fail --silent --show-error --proto '=https' \
        --connect-timeout 15 --max-time 90 --max-filesize 4194304 "$1"
}

# Only regenerated numeric records enter staging. Requests use IDs from the
# local catalog, never labels, URLs or extra objects from the public feed.
if [ -z "$input" ]; then
    command -v curl >/dev/null 2>&1 || fail "curl is required for downloading."
    inc=-
    if [ "$rebuild" = yes ]; then
        inc=$stage/elements.inc
        convert_orbits --builtin-inc > "$stage/current.inc" ||
            fail "A matching Data Pump catalog helper is required."
    elif [ -z "$app" ]; then
        [ "$(convert_orbits --check </dev/null)" = datapump-orbits-v1 ] ||
            fail "A matching Data Pump catalog helper is required."
    fi
    download 'https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn' |
        convert_orbits --primary "$stage/missing" "${satellites[@]}" > "$stage/selected.kvn" ||
        fail "The AMSAT publication could not be downloaded or validated."
    while IFS= read -r id; do
        case $id in ''|*[!0-9]*) fail "Invalid local catalog number." ;; esac
        printf 'Requesting NORAD %s from CelesTrak\n' "$id"
        download "https://celestrak.org/NORAD/elements/gp.php?CATNR=$id&FORMAT=KVN" |
            convert_orbits --one "$id" >> "$stage/selected.kvn" ||
            fail "Could not obtain the requested CelesTrak orbit for NORAD $id."
    done < "$stage/missing"
    convert_orbits --catalog "$stage/orbits.tle" "$stage/orbits.kvn" "$inc" "${satellites[@]}" \
        < "$stage/selected.kvn" || fail "Could not validate the complete satellite catalog."
elif [ "$input" = - ]; then
    convert_orbits "$stage/orbits.tle" "$stage/orbits.kvn" ||
        fail "Input orbital data was invalid or could not be checked."
else
    [ -f "$input" ] || fail "Input must be a regular file."
    cat -- "$input" | convert_orbits "$stage/orbits.tle" "$stage/orbits.kvn" ||
        fail "Input orbital data was invalid or could not be checked."
fi
if [ ! -s "$stage/orbits.tle" ] || [ ! -s "$stage/orbits.kvn" ]; then
    fail "The orbital helper did not produce both validated formats."
fi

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

if [ "$rebuild" = yes ]; then
    # Never replace a source snapshot that differs from the helper's input.
    # Stage beside the target so the rename stays atomic across filesystems.
    cmp -s "$stage/current.inc" "$catalog" ||
        fail "Prediction files saved. Source catalog changed or helper is out of date. Rebuild the helper and retry."
    if ! cmp -s "$stage/elements.inc" "$catalog"; then
        [ -s "$stage/elements.inc" ] || fail "Empty built-in catalog."
        candidate=$(mktemp "${catalog%/*}/.elements.inc.XXXXXXXX")
        cat "$stage/elements.inc" > "$candidate"
        chmod 644 "$candidate"
        mv -f "$candidate" "$catalog"
        candidate=
        printf 'Updated %s\n' "$catalog"
    fi
    # Even an unchanged snapshot can need a first build or a failed build retried.
    (umask "$original_umask" && cd -- "$script_dir" && ./build.sh) ||
        fail "Prediction files saved, but the Data Pump build failed. Run ./build.sh to retry."
    printf 'Built Data Pump with the updated predictions in %s/build/dev\n' "$script_dir"
fi
