#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/datapump-updater-test.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
export HOME="$tmp/home" XDG_DATA_HOME="$tmp/xdg"
mkdir -p "$HOME" "$tmp/bin"
case $(uname -s) in
    Darwin) dir="$HOME/Library/Application Support/datapump/satellites-predictions" ;;
    *) dir="$XDG_DATA_HOME/datapump/satellites-predictions" ;;
esac
cat > "$tmp/tle-source" <<'DATA'
RS-44
1 44909U 19096E   26356.34092062  .00000036  00000-0  92483-4 0  9998
2 44909  82.5202 214.6729 0218388  64.5499 297.8023 12.79750970326419
JO-97
1 43803U 18099AX  26356.43366534  .00007441  00000-0  19115-3 0  9997
2 43803  97.3905  60.4412 0004076 327.3587  32.7406 15.39587930442532
DATA
cat > "$tmp/gp-source" <<'DATA'
CCSDS_OMM_VERS       = 2.0
CREATION_DATE        =
ORIGINATOR           =
AMSAT_NAME           = RS-44
OBJECT_NAME          = RS-44 <untrusted name>
OBJECT_ID            = 2019-096E
EPOCH                = 2026-12-22T08:10:55.245672
MEAN_MOTION          = 12.7975097033
ECCENTRICITY         = 0.02183881234567
INCLINATION          = 82.5202123456
RA_OF_ASC_NODE       = 214.6729123456
ARG_OF_PERICENTER    = 64.5499123456
MEAN_ANOMALY         = 297.8023123456
NORAD_CAT_ID         = 44909
REV_AT_EPOCH         = 32641
BSTAR                = 9.248312345e-05
EPHEMERIS_TYPE       = 0
CLASSIFICATION_TYPE  = U
ELEMENT_SET_NO       = 999
MEAN_MOTION_DDOT     = 0.0
MEAN_MOTION_DOT      = 3.6e-07

CCSDS_OMM_VERS       = 2.0
CREATION_DATE        =
ORIGINATOR           =
AMSAT_NAME           = JO-97
OBJECT_NAME          = JO-97
OBJECT_ID            = 2018-099AX
EPOCH                = 2026-12-22T10:24:28.489376
MEAN_MOTION          = 15.3958793044
ECCENTRICITY         = 0.00040761234567
INCLINATION          = 97.3905123456
RA_OF_ASC_NODE       = 60.4412123456
ARG_OF_PERICENTER    = 327.3587123456
MEAN_ANOMALY         = 32.7406123456
NORAD_CAT_ID         = 43803
REV_AT_EPOCH         = 44253
BSTAR                = 1.911512345e-04
EPHEMERIS_TYPE       = 0
CLASSIFICATION_TYPE  = U
ELEMENT_SET_NO       = 999
MEAN_MOTION_DDOT     = 0.0
MEAN_MOTION_DOT      = 7.441e-05
DATA

cat > "$tmp/bin/date" <<'DATE'
#!/usr/bin/env bash
printf '%s\n' '2026-12-23-15_42'
DATE
cat > "$tmp/bin/curl" <<'CURL'
#!/usr/bin/env bash
set -euo pipefail
url=
for arg in "$@"; do case $arg in https://*) url=$arg ;; esac; done
case $url in
    https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
        [ "${FAKE_CURL_FAIL:-0}" = 0 ] || exit 22
        printf 'AMSAT\n' >> "$CURL_LOG"
        cat -- "${PRIMARY_FIXTURE:-$FIXTURE}" ;;
    https://celestrak.org/NORAD/elements/gp.php?CATNR=62391\&FORMAT=KVN)
        [ "${FAKE_CELESTRAK_FAIL:-0}" = 0 ] || exit 22
        printf '62391\n' >> "$CURL_LOG"
        cat -- "$FALLBACK_FIXTURE" ;;
    https://celestrak.org/NORAD/elements/gp.php?CATNR=25544\&FORMAT=KVN)
        printf '25544\n' >> "$CURL_LOG"
        cat -- "$ISS_FIXTURE" ;;
    *) printf 'Unexpected download URL: %s\n' "$url" >&2; exit 1 ;;
esac
CURL
chmod +x "$tmp/bin/date" "$tmp/bin/curl"
export PATH="$tmp/bin:$PATH" FIXTURE="$tmp/gp-source" CURL_LOG="$tmp/curl.log"
script="$root/update-satellite-predictions.sh"
helper=${2:-${DATAPUMP_ORBIT_UPDATE:-$root/build/dev/datapump-orbit-update}}
[ -x "$helper" ] || { printf 'Missing orbital helper: %s\n' "$helper" >&2; exit 1; }
export DATAPUMP_ORBIT_UPDATE="$helper"
installed_script="$tmp/installed-update.sh"
cp "$root/update-satellite-predictions.sh" "$installed_script"

"$script" --help | grep -q 'Usage:'
"$script" "$tmp/gp-source" >/dev/null
base="$dir/2026-12-23-15_42"
[ -s "$base-TLE.tle" ] && [ -s "$base-OMM.kvn" ]
grep -q '^1 44909U ' "$base-TLE.tle"
grep -q '^1 43803U ' "$base-TLE.tle"
grep -q '^CCSDS_OMM_VERS' "$base-OMM.kvn"
grep -q '0.02183881234567' "$base-OMM.kvn"
if grep -Eq 'untrusted name|OBJECT_NAME|AMSAT_NAME|CREATION_DATE|ORIGINATOR' "$base-OMM.kvn"; then
    printf 'Third-party fields were written into the validated KVN file\n' >&2; exit 1
fi
[ "$(wc -l < "$base-TLE.tle")" -eq 4 ]
if [ "$#" -gt 0 ]; then "$1" --check-updater "$base-TLE.tle"; fi

# A one-satellite TLE update makes a pair and has no records from the other.
head -n 3 "$tmp/tle-source" | "$script" - >/dev/null
[ -s "$base-001-TLE.tle" ] && [ -s "$base-001-OMM.kvn" ]
[ "$(grep -c '^1 ' "$base-001-TLE.tle")" -eq 1 ]
grep -q '^1 44909U ' "$base-001-TLE.tle"
if grep -q '43803' "$base-001-TLE.tle"; then exit 1; fi

# A later TLE-only replacement is represented by another paired event.
"$script" "$tmp/tle-source" >/dev/null
[ -s "$base-002-TLE.tle" ] && [ -s "$base-002-OMM.kvn" ]

# Removing an event cannot cause a later update to reuse its suffix.
rm "$base-001-TLE.tle" "$base-001-OMM.kvn"
"$script" "$tmp/tle-source" >/dev/null
[ -s "$base-003-TLE.tle" ] && [ -s "$base-003-OMM.kvn" ]
[ ! -e "$base-001-TLE.tle" ]

# KVN from standard input and CRLF TLE files are both validated locally.
"$script" - < "$tmp/gp-source" >/dev/null
[ -s "$base-004-TLE.tle" ] && [ -s "$base-004-OMM.kvn" ]
awk '{printf "%s\r\n", $0}' "$tmp/tle-source" > "$tmp/crlf"
"$script" "$tmp/crlf" >/dev/null
[ -s "$base-005-TLE.tle" ] && [ -s "$base-005-OMM.kvn" ]

# Independent concurrent writers each publish an intact companion pair.
"$script" "$tmp/tle-source" >/dev/null & p1=$!
"$script" "$tmp/tle-source" >/dev/null & p2=$!
"$script" "$tmp/tle-source" >/dev/null & p3=$!
wait "$p1"; wait "$p2"; wait "$p3"
for n in 006 007 008; do
    [ -s "$base-$n-TLE.tle" ] && [ -s "$base-$n-OMM.kvn" ]
done

# Alpha-5 catalog numbers remain supported in the companion records.
awk '
    /^[12] / {
        line=substr($0,1,2) "A0001" substr($0,8,61)
        sum=0
        for(i=1;i<=68;i++) {
            c=substr(line,i,1)
            if(c ~ /[0-9]/) sum+=c+0
            else if(c=="-") sum++
        }
        printf "%s%d\n",line,sum%10
    }
' <(sed -n '2,3p' "$tmp/tle-source") > "$tmp/alpha"
"$script" "$tmp/alpha" >/dev/null
grep -q '^1 A0001U ' "$base-009-TLE.tle"

# A legacy update or even a single surviving companion occupies its suffix.
touch "$base-017.satpred"
"$script" "$tmp/tle-source" >/dev/null
[ -s "$base-018-TLE.tle" ] && [ -s "$base-018-OMM.kvn" ]
cp "$base-018-OMM.kvn" "$base-020-OMM.kvn"
"$script" "$tmp/tle-source" >/dev/null
[ ! -e "$base-020-TLE.tle" ]
[ -s "$base-021-TLE.tle" ] && [ -s "$base-021-OMM.kvn" ]

count_before=$(find "$dir" -type f | wc -l)
reject() {
    if "$installed_script" "$1" >"$tmp/output" 2>"$tmp/error"; then
        printf 'Unexpected acceptance: %s\n' "$1" >&2
        exit 1
    fi
}
printf '<html>error</html>\n' > "$tmp/bad"
reject "$tmp/bad"
printf 'name\000\n' > "$tmp/bad"
sed -n '2,3p' "$tmp/tle-source" >> "$tmp/bad"
reject "$tmp/bad"
head -n 2 "$tmp/tle-source" > "$tmp/bad"
reject "$tmp/bad"
cat "$tmp/tle-source" > "$tmp/bad"
printf 'unfinished name\n' >> "$tmp/bad"
reject "$tmp/bad"
cat "$tmp/tle-source" "$tmp/tle-source" > "$tmp/bad"
reject "$tmp/bad"
sed 's/9998$/9990/' "$tmp/tle-source" > "$tmp/bad"
reject "$tmp/bad"
sed 's/0.02183881234567/not-a-number/' "$tmp/gp-source" > "$tmp/bad-kvn"
reject "$tmp/bad-kvn"
awk 'BEGIN {for(i=0;i<4194305;i++) printf "x"}' > "$tmp/bad"
reject "$tmp/bad"
[ "$(find "$dir" -type f | wc -l)" -eq "$count_before" ]

latest_pair() {
    # These checks follow event 021 in the same mock minute. Exclude the
    # unsuffixed TLE, which sorts after all numbered files in the C locale.
    find "$dir" -name '*-[0-9][0-9][0-9]-TLE.tle' -print | LC_ALL=C sort | tail -n 1
}

# Seed exact catalog fixtures from the native built-in GP serializer. The
# primary has every required spacecraft except LASARsat. Unknown valid GP
# records in that source must never enter application output.
"$helper" --builtin-kvn > "$tmp/all.kvn"
awk -v primary="$tmp/amsat.kvn" -v fallback="$tmp/fallback.kvn" '
    BEGIN { RS=""; ORS="\n\n" }
    { print > (/NORAD_CAT_ID = 62391\n/ ? fallback : primary) }
' "$tmp/all.kvn"
[ "$(grep -c '^CCSDS_OMM_VERS' "$tmp/amsat.kvn")" -eq 11 ]
[ "$(grep -c '^CCSDS_OMM_VERS' "$tmp/fallback.kvn")" -eq 1 ]
awk '
    BEGIN { RS=""; ORS="\n\n" }
    {
        print $0
        if(NR==1) { extra=$0; sub(/NORAD_CAT_ID = [0-9]+/,"NORAD_CAT_ID = 99999",extra); print extra }
    }
' "$tmp/all.kvn" > "$tmp/amsat-with-extra.kvn"
export PRIMARY_FIXTURE="$tmp/amsat-with-extra.kvn" FALLBACK_FIXTURE="$tmp/fallback.kvn"
: > "$CURL_LOG"
"$installed_script" >/dev/null
grep -q '^AMSAT$' "$CURL_LOG"
[ "$(wc -l < "$CURL_LOG")" -eq 1 ]
latest=$(latest_pair)
latest_stem=${latest%-TLE.tle}
[ -s "$latest_stem-OMM.kvn" ]
[ "$(grep -c '^1 ' "$latest")" -eq 12 ]
[ "$(grep -c '^CCSDS_OMM_VERS' "$latest_stem-OMM.kvn")" -eq 12 ]
grep -q '^NORAD_CAT_ID = 62391$' "$latest_stem-OMM.kvn"
# The same records must produce the same two files as direct native export.
"$helper" "$tmp/reference.tle" "$tmp/reference.kvn" < "$tmp/all.kvn"
cmp "$tmp/reference.tle" "$latest"
cmp "$tmp/reference.kvn" "$latest_stem-OMM.kvn"

# A partial bulletin is completed from one validated CelesTrak record.
export PRIMARY_FIXTURE="$tmp/amsat.kvn"
: > "$CURL_LOG"
"$installed_script" >/dev/null
[ "$(wc -l < "$CURL_LOG")" -eq 2 ]
[ "$(tail -n 1 "$CURL_LOG")" = 62391 ]
latest=$(latest_pair)
latest_stem=${latest%-TLE.tle}
[ "$(grep -c '^1 ' "$latest")" -eq 12 ]
[ "$(grep -c '^CCSDS_OMM_VERS' "$latest_stem-OMM.kvn")" -eq 12 ]

# A missing LASARsat and an older ISS each get one specific request.
export ISS_FIXTURE="$tmp/iss.kvn"
awk 'BEGIN { RS=""; ORS="\n\n" } /NORAD_CAT_ID = 25544\n/' "$tmp/all.kvn" > "$ISS_FIXTURE"
awk 'BEGIN { RS=""; ORS="\n\n" }
     /NORAD_CAT_ID = 25544\n/ {sub(/EPOCH = [^\n]+/,"EPOCH = 2025-01-01T00:00:00")}
     {print}' "$tmp/amsat.kvn" > "$tmp/older.kvn"
: > "$CURL_LOG"
PRIMARY_FIXTURE="$tmp/older.kvn" "$installed_script" >/dev/null
printf 'AMSAT\n25544\n62391\n' | cmp - "$CURL_LOG"
latest=$(latest_pair)
cmp "$tmp/reference.kvn" "${latest%-TLE.tle}-OMM.kvn"

# A complete source checkout gets only the native generated element include
# and invokes the supported build entry point. This checkout is a stub, so no
# app build or mutation of the real repository occurs in this test.
mkdir -p "$tmp/checkout/src/satellite" "$tmp/checkout/tools"
cp "$installed_script" "$tmp/checkout/update-satellite-predictions.sh"
cp "$helper" "$tmp/checkout/datapump-orbit-update"
cp "$root/CMakeLists.txt" "$tmp/checkout/CMakeLists.txt"
cp "$root/src/satellite/elements.cpp" "$tmp/checkout/src/satellite/elements.cpp"
cp "$root/tools/orbit_update.cpp" "$tmp/checkout/tools/orbit_update.cpp"
cp "$root/src/satellite/elements.inc" "$tmp/checkout/src/satellite/elements.inc"
cp "$tmp/checkout/src/satellite/elements.inc" "$tmp/initial-elements.inc"
cat > "$tmp/checkout/build.sh" <<'BUILD'
#!/usr/bin/env bash
set -eu
printf 'called\n' >> "$BUILD_LOG"
[ "${BUILD_FAIL:-0}" = 0 ] || exit 9
BUILD
chmod +x "$tmp/checkout/build.sh"
sed '/^NORAD_CAT_ID = 25544$/,/^BSTAR = / { /^BSTAR = /s/.*/BSTAR = 0.00016599819/; }' \
    "$tmp/all.kvn" > "$tmp/changed.kvn"
export BUILD_LOG="$tmp/build.log" PRIMARY_FIXTURE="$tmp/changed.kvn"
"$tmp/checkout/update-satellite-predictions.sh" --no-rebuild >/dev/null
[ ! -s "$BUILD_LOG" ]
cmp -s "$tmp/initial-elements.inc" "$tmp/checkout/src/satellite/elements.inc"
"$tmp/checkout/update-satellite-predictions.sh" >/dev/null
[ -s "$tmp/checkout/src/satellite/elements.inc" ]
grep -Fq '0.00016599819' "$tmp/checkout/src/satellite/elements.inc"
[ -s "$BUILD_LOG" ]

# A failed application rebuild remains an error after the independently
# committed local prediction pair, and its generated catalog stays inspectable.
cp "$tmp/checkout/src/satellite/elements.inc" "$tmp/generated-elements.inc"
cp "$tmp/initial-elements.inc" "$tmp/checkout/src/satellite/elements.inc"
pairs_before=$(find "$dir" -name '*-OMM.kvn' | wc -l)
export BUILD_FAIL=1
if "$tmp/checkout/update-satellite-predictions.sh" > "$tmp/build-output" 2> "$tmp/build-error"; then
    printf 'Unexpected success after a source build failure\n' >&2
    exit 1
fi
grep -qi 'build failed' "$tmp/build-error"
[ "$(wc -l < "$BUILD_LOG")" -eq 2 ]
[ "$(find "$dir" -name '*-OMM.kvn' | wc -l)" -eq $((pairs_before+1)) ]
cmp -s "$tmp/generated-elements.inc" "$tmp/checkout/src/satellite/elements.inc"
latest=$(latest_pair)
[ -s "${latest%-TLE.tle}-OMM.kvn" ]
unset BUILD_FAIL

# Ship exactly two files. Neither source nor a compiler, display, or
# external helper is available. Exercise the real app's offline command.
export PRIMARY_FIXTURE="$tmp/amsat.kvn"
for executable in "${@:3}"; do
    (
        unset DATAPUMP_ORBIT_UPDATE DISPLAY WAYLAND_DISPLAY
        export CXX="$tmp/no-compiler"
        package="$tmp/standalone ${executable##*/}"
        mkdir "$package"
        cp "$installed_script" "$package/update-satellite-predictions.sh"
        cp "$executable" "$package/"
        cd "$tmp"
        "$package/update-satellite-predictions.sh" >/dev/null
        latest=$(latest_pair)
        cmp "$tmp/reference.tle" "$latest"
        cmp "$tmp/reference.kvn" "${latest%-TLE.tle}-OMM.kvn"
        "$package/update-satellite-predictions.sh" - < "$tmp/gp-source" >/dev/null
        latest=$(latest_pair)
        cmp "$base-TLE.tle" "$latest"
        cmp "$base-OMM.kvn" "${latest%-TLE.tle}-OMM.kvn"

        # A separately distributed script can carry a newer selection.
        sed 's/^    62391 /    99999 /' "$installed_script" > "$package/update-satellite-predictions.sh"
        PRIMARY_FIXTURE="$tmp/amsat-with-extra.kvn" "$package/update-satellite-predictions.sh" >/dev/null
        latest=$(latest_pair)
        grep -q '^NORAD_CAT_ID = 99999$' "${latest%-TLE.tle}-OMM.kvn"
        if grep -q '^NORAD_CAT_ID = 62391$' "${latest%-TLE.tle}-OMM.kvn"; then exit 1; fi
    )
done

# A retrieval failure leaves every existing prediction event intact.
count_before=$(find "$dir" -type f | wc -l)
export FAKE_CURL_FAIL=1
reject ""
unset FAKE_CURL_FAIL
[ "$(find "$dir" -type f | wc -l)" -eq "$count_before" ]
export FAKE_CELESTRAK_FAIL=1
reject ""
unset FAKE_CELESTRAK_FAIL
[ "$(find "$dir" -type f | wc -l)" -eq "$count_before" ]
sed 's/NORAD_CAT_ID = 62391/NORAD_CAT_ID = 62392/' "$tmp/fallback.kvn" > "$tmp/wrong-fallback.kvn"
export FALLBACK_FIXTURE="$tmp/wrong-fallback.kvn"
reject ""
[ "$(find "$dir" -type f | wc -l)" -eq "$count_before" ]
sed 's/BSTAR = .*/BSTAR = invalid/' "$tmp/fallback.kvn" > "$tmp/bad-fallback.kvn"
export FALLBACK_FIXTURE="$tmp/bad-fallback.kvn"
reject ""
[ "$(find "$dir" -type f | wc -l)" -eq "$count_before" ]
[ -z "$(find "$dir" -name '.datapump-update.*' -print)" ]

if [ "$(uname -s)" != Darwin ]; then
    unset XDG_DATA_HOME
    "$script" "$tmp/tle-source" >/dev/null
    [ -s "$HOME/.local/share/datapump/satellites-predictions/2026-12-23-15_42-TLE.tle" ]
    [ -s "$HOME/.local/share/datapump/satellites-predictions/2026-12-23-15_42-OMM.kvn" ]
fi
printf 'Satellite updater checks passed\n'
