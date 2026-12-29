#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "usage: build-tools.sh SOURCE_CHECKOUT BUILD_DIR [OUTPUT_DIR]" >&2
    exit 2
fi

source_root=$(cd "$1" && pwd)
build_root=$(cd "$2" && pwd)
tools_root=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
out_root=${3:-"$build_root/to108-matrix-tools"}
mkdir -p "$out_root"
out_root=$(cd "$out_root" && pwd)

revision=$(git -C "$source_root" rev-parse HEAD)
if [[ "$revision" != 71af71f464ed7aa34eb7a726f23cdca6fa0516c2 ]]; then
    echo "expected source revision 71af71f4, got $revision" >&2
    exit 1
fi
[[ -s "$build_root/build.ninja" ]] || {
    echo "no Ninja build at $build_root; build the 71af71f4 checkout first" >&2
    exit 1
}

mapfile -t libs < <(awk '
    /^build test_satellite_interruptions:/ { found=1 }
    found && /^  LINK_LIBRARIES =/ {
        sub(/^  LINK_LIBRARIES = /, "")
        print
        exit
    }
' "$build_root/build.ninja")
[[ ${#libs[@]} -eq 1 ]] || {
    echo "could not read native link dependencies from build.ninja" >&2
    exit 1
}
read -r -a libraries <<< "${libs[0]}"

(
    cd "$build_root"
    for i in "${!libraries[@]}"; do
        case "${libraries[i]}" in
            libdatapump*.a|third_party/xz/liblzma.a)
                libraries[i]="$build_root/${libraries[i]}"
                ;;
        esac
    done
    common=(
        -std=c++20 -DNDEBUG -O2 -fno-fast-math -ffp-contract=off -pthread
        -I"$source_root/include" -I"$source_root/src"
        -I"$source_root/src/gui" -I"$source_root"
    )
    native_objects=("$build_root"/CMakeFiles/datapump_audio_native.dir/src/*.o)
    for tool in replay render forecast; do
        g++ "${common[@]}" "$tools_root/$tool.cpp" "${native_objects[@]}" \
            -Wl,--start-group "${libraries[@]}" -Wl,--end-group \
            -l:libasound.so.2 -l:libfftw3f.so.3 \
            -o "$out_root/to108-$tool"
    done
    g++ "${common[@]}" "$(dirname "$tools_root")/marker.cpp" "${native_objects[@]}" \
        -Wl,--start-group "${libraries[@]}" -Wl,--end-group \
        -l:libasound.so.2 -l:libfftw3f.so.3 \
        -o "$out_root/to108-marker"
)

printf 'Built offline tools in %s\n' "$out_root"
