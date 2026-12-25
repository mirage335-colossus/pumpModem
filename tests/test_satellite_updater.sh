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
[ "$url" = 'https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn' ]
[ "${FAKE_CURL_FAIL:-0}" = 0 ] || exit 22
cat -- "$FIXTURE"
CURL
chmod +x "$tmp/bin/date" "$tmp/bin/curl"
export PATH="$tmp/bin:$PATH" FIXTURE="$tmp/gp-source"
script="$root/update-satellite-predictions.sh"
helper=${2:-${DATAPUMP_ORBIT_UPDATE:-$root/build/dev/datapump-orbit-update}}
[ -x "$helper" ] || { printf 'Missing orbital helper: %s\n' "$helper" >&2; exit 1; }
export DATAPUMP_ORBIT_UPDATE="$helper"

"$script" --help | grep -q 'Usage:'
"$script" >/dev/null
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
! grep -q '43803' "$base-001-TLE.tle"

# A later TLE-only replacement is represented by another paired event.
"$script" "$tmp/tle-source" >/dev/null
[ -s "$base-002-TLE.tle" ] && [ -s "$base-002-OMM.kvn" ]

# Removing an event cannot cause a later update to reuse its suffix.
rm "$base-001-TLE.tle" "$base-001-OMM.kvn"
"$script" "$tmp/tle-source" >/dev/null
[ -s "$base-003-TLE.tle" ] && [ -s "$base-003-OMM.kvn" ]
[ ! -e "$base-001-TLE.tle" ]

# KVN from standard input and CRLF TLE files are both validated locally.
cat "$tmp/gp-source" | "$script" - >/dev/null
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
    if "$script" "$1" >"$tmp/output" 2>"$tmp/error"; then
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
export FAKE_CURL_FAIL=1
reject ""
unset FAKE_CURL_FAIL
[ "$(find "$dir" -type f | wc -l)" -eq "$count_before" ]
[ -z "$(find "$dir" -name '.datapump-update.*' -print)" ]

if [ "$(uname -s)" != Darwin ]; then
    unset XDG_DATA_HOME
    "$script" "$tmp/tle-source" >/dev/null
    [ -s "$HOME/.local/share/datapump/satellites-predictions/2026-12-23-15_42-TLE.tle" ]
    [ -s "$HOME/.local/share/datapump/satellites-predictions/2026-12-23-15_42-OMM.kvn" ]
fi
printf 'Satellite updater checks passed\n'
