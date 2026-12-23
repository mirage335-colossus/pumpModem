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
cat > "$tmp/fixture" <<'DATA'
RS-44
1 44909U 19096E   26356.34092062  .00000036  00000-0  92483-4 0  9998
2 44909  82.5202 214.6729 0218388  64.5499 297.8023 12.79750970326419
JO-97
1 43803U 18099AX  26356.43366534  .00007441  00000-0  19115-3 0  9997
2 43803  97.3905  60.4412 0004076 327.3587  32.7406 15.39587930442532
DATA
cat > "$tmp/bin/date" <<'DATE'
#!/usr/bin/env bash
printf '%s\n' '2026-12-23-15_42'
DATE
cat > "$tmp/bin/curl" <<'CURL'
#!/usr/bin/env bash
set -euo pipefail
output=
url=
while [ "$#" -gt 0 ]; do
    case $1 in
        --output) output=$2; shift 2 ;;
        https://*) url=$1; shift ;;
        *) shift ;;
    esac
done
[ "$url" = 'https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.tle' ]
[ "${FAKE_CURL_FAIL:-0}" = 0 ] || exit 22
cp "$FIXTURE" "$output"
CURL
chmod +x "$tmp/bin/date" "$tmp/bin/curl"
export PATH="$tmp/bin:$PATH" FIXTURE="$tmp/fixture"
script="$root/update-satellite-predictions.sh"
"$script" --help | grep -q 'Usage:'
"$script" >/dev/null
base="$dir/2026-12-23-15_42"
[ -f "$base.satpred" ]
grep -q '^TLE 44909$' "$base.satpred"
grep -q '^TLE 43803$' "$base.satpred"
[ "$(head -n 1 "$base.satpred")" = 'DATAPUMP-SATELLITES 1' ]
[ "$(tail -n 1 "$base.satpred")" = END ]
if [ "$#" -gt 0 ]; then "$1" --check-updater "$base.satpred"; fi
# A one-satellite update has no copied records from the preceding event.
head -n 3 "$tmp/fixture" | "$script" - >/dev/null
[ -f "$base-001.satpred" ]
[ "$(grep -c '^TLE ' "$base-001.satpred")" -eq 1 ]
if grep -q '43803' "$base-001.satpred"; then exit 1; fi
# Removing an event cannot cause a later update to reuse its suffix.
"$script" "$tmp/fixture" >/dev/null
rm "$base-001.satpred"
"$script" "$tmp/fixture" >/dev/null
[ -f "$base-003.satpred" ] && [ ! -e "$base-001.satpred" ]
# CRLF input preserves the element lines.
awk '{printf "%s\r\n", $0}' "$tmp/fixture" > "$tmp/crlf"
"$script" "$tmp/crlf" >/dev/null
cmp "$base.satpred" "$base-004.satpred"
# Independent concurrent writers must each publish a complete event.
"$script" "$tmp/fixture" >/dev/null & p1=$!
"$script" "$tmp/fixture" >/dev/null & p2=$!
"$script" "$tmp/fixture" >/dev/null & p3=$!
wait "$p1"; wait "$p2"; wait "$p3"
for n in 005 006 007; do cmp "$base.satpred" "$base-$n.satpred"; done
# Alpha-5 catalog numbers are converted to the same integer used by Orbit.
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
' "$tmp/fixture" | head -n 2 > "$tmp/alpha"
"$script" "$tmp/alpha" >/dev/null
grep -q '^TLE 100001$' "$base-008.satpred"
count_before=$(find "$dir" -name '*.satpred' | wc -l)
reject() {
    if "$script" "$1" >"$tmp/output" 2>"$tmp/error"; then
        printf 'Unexpected acceptance: %s\n' "$1" >&2
        exit 1
    fi
}
printf '<html>error</html>\n' > "$tmp/bad"
reject "$tmp/bad"
printf 'name\000\n' > "$tmp/bad"
sed -n '2,3p' "$tmp/fixture" >> "$tmp/bad"
reject "$tmp/bad"
head -n 2 "$tmp/fixture" > "$tmp/bad"
reject "$tmp/bad"
cat "$tmp/fixture" > "$tmp/bad"
printf 'unfinished name\n' >> "$tmp/bad"
reject "$tmp/bad"
cat "$tmp/fixture" "$tmp/fixture" > "$tmp/bad"
reject "$tmp/bad"
sed 's/9998$/9990/' "$tmp/fixture" > "$tmp/bad"
reject "$tmp/bad"
awk 'BEGIN {for(i=0;i<4194305;i++) printf "x"}' > "$tmp/bad"
reject "$tmp/bad"
export FAKE_CURL_FAIL=1
reject ""
unset FAKE_CURL_FAIL
[ "$(find "$dir" -name '*.satpred' | wc -l)" -eq "$count_before" ]
[ -z "$(find "$dir" -name '.datapump-update.*' -print)" ]
if [ "$(uname -s)" != Darwin ]; then
    unset XDG_DATA_HOME
    "$script" "$tmp/fixture" >/dev/null
    cmp "$base.satpred" "$HOME/.local/share/datapump/satellites-predictions/2026-12-23-15_42.satpred"
fi
printf 'Satellite updater checks passed\n'
